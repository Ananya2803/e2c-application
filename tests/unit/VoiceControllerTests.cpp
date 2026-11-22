#include "application/voice/VoiceCommandController.h"
#include "application/voice/VoiceToolCatalog.h"
#include "../helpers/VoiceTestFakes.h"

#include <QJsonObject>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include <utility>

using e2c::application::voice::ChatMessage;
using e2c::application::voice::ChatResponse;
using e2c::application::voice::LlmToolClient;
using e2c::application::voice::registerVehicleTools;
using e2c::application::voice::SpeechTranscriber;
using e2c::application::voice::ToolCall;
using e2c::application::voice::TranscriptionResult;
using e2c::application::voice::VoiceCommandController;
using e2c::application::voice::VoiceCommandDispatcher;
using e2c::application::voice::VoiceSessionState;
using e2c::application::voice::VoiceToolRegistry;
using e2c::testhelpers::FakeAssetDirectory;
using e2c::testhelpers::FakeVehicleCommandApi;
using e2c::testhelpers::makeUavAsset;

namespace {

// Replays scripted responses; completes synchronously like a instant server.
class FakeLlmToolClient : public LlmToolClient {
public:
  QVector<ChatResponse> scriptedResponses;
  QVector<QVector<ChatMessage>> receivedConversations;

  void chat(const QVector<ChatMessage>& messages, const QJsonArray&, QObject*,
            std::function<void(ChatResponse)> callback) override {
    receivedConversations.append(messages);
    if (scriptedResponses.isEmpty()) {
      ChatResponse fallback;
      fallback.ok = true;
      fallback.message = {"assistant", "Done.", {}, {}};
      callback(fallback);
      return;
    }
    callback(scriptedResponses.takeFirst());
  }
};

class FakeSpeechTranscriber : public SpeechTranscriber {
public:
  TranscriptionResult nextResult{true, "arm the drone", {}};
  bool cancelled = false;

  void transcribeAsync(std::vector<float>, QObject*,
                       std::function<void(TranscriptionResult)> callback) override {
    callback(nextResult);
  }
  void cancel() override {
    cancelled = true;
  }
  bool isReady() const override {
    return true;
  }
};

ChatResponse toolCallResponse(QVector<ToolCall> calls) {
  ChatResponse response;
  response.ok = true;
  response.message.role = "assistant";
  response.message.toolCalls = std::move(calls);
  return response;
}

ChatResponse textResponse(const QString& text) {
  ChatResponse response;
  response.ok = true;
  response.message = {"assistant", text, {}, {}};
  return response;
}

struct ControllerFixture {
  VoiceToolRegistry registry;
  FakeAssetDirectory assets;
  FakeVehicleCommandApi uavApi;
  FakeLlmToolClient llm;
  FakeSpeechTranscriber transcriber;
  std::optional<VoiceCommandDispatcher> dispatcher;
  std::optional<VoiceCommandController> controller;

  ControllerFixture() {
    registerVehicleTools(registry);
    assets.assets.push_back(makeUavAsset("FALCON-1", true));
    assets.apis["FALCON-1"] = &uavApi;
    dispatcher.emplace(registry, assets);
    controller.emplace(transcriber, llm, *dispatcher, assets, registry);
  }
};

} // namespace

class VoiceControllerTests : public QObject {
  Q_OBJECT

private slots:
  void plainTextResponseGoesStraightToIdle();
  void benignToolExecutesWithoutConfirmation();
  void criticalToolWaitsForConfirmation();
  void rejectedToolIsNotExecutedAndReportedToModel();
  void failedCriticalToolShortCircuitsQueue();
  void confirmedSequenceExecutesInOrder();
  void chatRoundsAreCapped();
  void systemPromptListsAssetsAndSelection();
  void llmErrorFailsSession();
  void pttFlowTranscribesThenRunsSession();
  void pttTranscriptSnapsMisheardCallsign();
  void typedCommandIsNotSnapped();
  void unattendedConfirmationTimesOut();
};

void VoiceControllerTests::plainTextResponseGoesStraightToIdle() {
  ControllerFixture fixture;
  fixture.llm.scriptedResponses = {textResponse("Which vehicle do you mean?")};
  QSignalSpy assistantSpy(&*fixture.controller, &VoiceCommandController::assistantMessage);

  fixture.controller->submitTextCommand("do the thing");

  QCOMPARE(assistantSpy.count(), 1);
  QCOMPARE(assistantSpy.first().first().toString(), QString("Which vehicle do you mean?"));
  QVERIFY(fixture.controller->state() == VoiceSessionState::Idle);
  QCOMPARE(fixture.uavApi.commandCount, 0);
}

void VoiceControllerTests::benignToolExecutesWithoutConfirmation() {
  ControllerFixture fixture;
  fixture.llm.scriptedResponses = {toolCallResponse({{"call-1", "hold_position", QJsonObject{}}}),
                                   textResponse("Holding position.")};
  QSignalSpy confirmationSpy(&*fixture.controller, &VoiceCommandController::confirmationRequired);
  QSignalSpy executedSpy(&*fixture.controller, &VoiceCommandController::toolExecuted);

  fixture.controller->submitTextCommand("hold position");

  QCOMPARE(confirmationSpy.count(), 0);
  QCOMPARE(executedSpy.count(), 1);
  QCOMPARE(fixture.uavApi.lastCommand, QString("setHoldMode"));
  QVERIFY(fixture.controller->state() == VoiceSessionState::Idle);
}

void VoiceControllerTests::criticalToolWaitsForConfirmation() {
  ControllerFixture fixture;
  fixture.llm.scriptedResponses = {toolCallResponse({{"call-1", "arm_vehicle", QJsonObject{}}}),
                                   textResponse("Armed.")};
  QSignalSpy confirmationSpy(&*fixture.controller, &VoiceCommandController::confirmationRequired);

  fixture.controller->submitTextCommand("arm the drone");

  QCOMPARE(confirmationSpy.count(), 1);
  QVERIFY(fixture.controller->state() == VoiceSessionState::AwaitingConfirmation);
  QCOMPARE(fixture.uavApi.commandCount, 0); // Nothing executes before the operator confirms.

  fixture.controller->confirmToolCall("call-1");

  QCOMPARE(fixture.uavApi.lastCommand, QString("arm"));
  QVERIFY(fixture.controller->state() == VoiceSessionState::Idle);
}

void VoiceControllerTests::rejectedToolIsNotExecutedAndReportedToModel() {
  ControllerFixture fixture;
  fixture.llm.scriptedResponses = {toolCallResponse({{"call-1", "arm_vehicle", QJsonObject{}}}),
                                   textResponse("Understood, not arming.")};

  fixture.controller->submitTextCommand("arm the drone");
  fixture.controller->rejectToolCall("call-1");

  QCOMPARE(fixture.uavApi.commandCount, 0);
  QVERIFY(fixture.controller->state() == VoiceSessionState::Idle);
  // The follow-up conversation must tell the model the operator rejected the command.
  QCOMPARE(fixture.llm.receivedConversations.size(), 2);
  const auto& followUp = fixture.llm.receivedConversations.last();
  bool sawRejection = false;
  for (const auto& message : followUp) {
    if (message.role == "tool" && message.content.contains("rejected")) {
      sawRejection = true;
    }
  }
  QVERIFY(sawRejection);
}

void VoiceControllerTests::failedCriticalToolShortCircuitsQueue() {
  ControllerFixture fixture;
  fixture.uavApi.nextResult = {false, "pre-arm checks failed"};
  fixture.llm.scriptedResponses = {
      toolCallResponse({{"call-1", "arm_vehicle", QJsonObject{}},
                        {"call-2", "takeoff", QJsonObject{{"altitude_meters", 20.0}}}}),
      textResponse("Arming failed, takeoff skipped.")};
  QSignalSpy confirmationSpy(&*fixture.controller, &VoiceCommandController::confirmationRequired);

  fixture.controller->submitTextCommand("arm and take off to twenty meters");
  QCOMPARE(confirmationSpy.count(), 1);
  fixture.controller->confirmToolCall("call-1");

  // Arm failed, so takeoff must never ask for confirmation nor execute.
  QCOMPARE(confirmationSpy.count(), 1);
  QCOMPARE(fixture.uavApi.lastCommand, QString("arm"));
  QCOMPARE(fixture.uavApi.commandCount, 1);
  QVERIFY(fixture.controller->state() == VoiceSessionState::Idle);
}

void VoiceControllerTests::confirmedSequenceExecutesInOrder() {
  ControllerFixture fixture;
  fixture.llm.scriptedResponses = {
      toolCallResponse({{"call-1", "arm_vehicle", QJsonObject{}},
                        {"call-2", "takeoff", QJsonObject{{"altitude_meters", 20.0}}}}),
      textResponse("Armed and climbing.")};
  QSignalSpy confirmationSpy(&*fixture.controller, &VoiceCommandController::confirmationRequired);

  fixture.controller->submitTextCommand("arm and take off to twenty meters");
  QCOMPARE(confirmationSpy.count(), 1);
  fixture.controller->confirmToolCall("call-1");
  QCOMPARE(fixture.uavApi.lastCommand, QString("arm"));

  // Takeoff's confirmation only appears after arm executed.
  QCOMPARE(confirmationSpy.count(), 2);
  fixture.controller->confirmToolCall("call-2");
  QCOMPARE(fixture.uavApi.lastCommand, QString("takeoff"));
  QCOMPARE(fixture.uavApi.lastAltitudeMeters, 20.0);
  QCOMPARE(fixture.uavApi.commandCount, 2);
  QVERIFY(fixture.controller->state() == VoiceSessionState::Idle);
}

void VoiceControllerTests::chatRoundsAreCapped() {
  ControllerFixture fixture;
  // Model keeps demanding the same benign tool forever; the controller must stop by itself.
  for (int i = 0; i < 10; ++i) {
    fixture.llm.scriptedResponses.append(
        toolCallResponse({{QString("call-%1").arg(i), "hold_position", QJsonObject{}}}));
  }

  fixture.controller->submitTextCommand("hold position");

  QVERIFY(fixture.llm.receivedConversations.size() <= 3);
  QVERIFY(fixture.controller->state() == VoiceSessionState::Idle);
}

void VoiceControllerTests::systemPromptListsAssetsAndSelection() {
  ControllerFixture fixture;
  fixture.llm.scriptedResponses = {textResponse("Hi.")};

  fixture.controller->submitTextCommand("hello");

  const auto& conversation = fixture.llm.receivedConversations.first();
  QCOMPARE(conversation.first().role, QString("system"));
  QVERIFY(conversation.first().content.contains("FALCON-1"));
  QVERIFY(conversation.first().content.contains("Currently selected vehicle: FALCON-1"));
}

void VoiceControllerTests::llmErrorFailsSession() {
  ControllerFixture fixture;
  ChatResponse errorResponse;
  errorResponse.ok = false;
  errorResponse.error = "connection refused";
  fixture.llm.scriptedResponses = {errorResponse};
  QSignalSpy failedSpy(&*fixture.controller, &VoiceCommandController::sessionFailed);

  fixture.controller->submitTextCommand("arm the drone");

  QCOMPARE(failedSpy.count(), 1);
  QVERIFY(failedSpy.first().first().toString().contains("connection refused"));
  QVERIFY(fixture.controller->state() == VoiceSessionState::Error);
}

void VoiceControllerTests::pttFlowTranscribesThenRunsSession() {
  ControllerFixture fixture;
  fixture.transcriber.nextResult = {true, "hold position", {}};
  fixture.llm.scriptedResponses = {toolCallResponse({{"call-1", "hold_position", QJsonObject{}}}),
                                   textResponse("Holding.")};
  QSignalSpy transcriptSpy(&*fixture.controller, &VoiceCommandController::transcriptReady);

  fixture.controller->beginPttSession();
  QVERIFY(fixture.controller->state() == VoiceSessionState::Recording);
  fixture.controller->finishPttSession(std::vector<float>(16000, 0.1F));

  QCOMPARE(transcriptSpy.count(), 1);
  QCOMPARE(transcriptSpy.first().first().toString(), QString("hold position"));
  QCOMPARE(fixture.uavApi.lastCommand, QString("setHoldMode"));
  QVERIFY(fixture.controller->state() == VoiceSessionState::Idle);
}

void VoiceControllerTests::pttTranscriptSnapsMisheardCallsign() {
  ControllerFixture fixture;
  fixture.transcriber.nextResult = {true, "Falcon won, hold position.", {}};
  fixture.llm.scriptedResponses = {textResponse("Holding.")};
  QSignalSpy transcriptSpy(&*fixture.controller, &VoiceCommandController::transcriptReady);

  fixture.controller->beginPttSession();
  fixture.controller->finishPttSession(std::vector<float>(16000, 0.1F));

  QCOMPARE(transcriptSpy.count(), 1);
  QCOMPARE(transcriptSpy.first().first().toString(), QString("FALCON-1, hold position."));
  QCOMPARE(fixture.llm.receivedConversations.first().last().content,
           QString("FALCON-1, hold position."));
}

void VoiceControllerTests::typedCommandIsNotSnapped() {
  ControllerFixture fixture;
  fixture.llm.scriptedResponses = {textResponse("Which vehicle?")};
  QSignalSpy transcriptSpy(&*fixture.controller, &VoiceCommandController::transcriptReady);

  fixture.controller->submitTextCommand("falcon won, hold position");

  QCOMPARE(transcriptSpy.first().first().toString(), QString("falcon won, hold position"));
}

void VoiceControllerTests::unattendedConfirmationTimesOut() {
  ControllerFixture fixture;
  fixture.llm.scriptedResponses = {toolCallResponse({{"call-1", "arm_vehicle", QJsonObject{}}}),
                                   textResponse("Timed out, not armed.")};
  QSignalSpy closedSpy(&*fixture.controller, &VoiceCommandController::confirmationClosed);

  // A sub-second timeout keeps the test fast; production default is 30 s.
  fixture.controller->setConfirmationTimeoutSeconds(0);
  fixture.controller->submitTextCommand("arm the drone");
  QVERIFY(fixture.controller->state() == VoiceSessionState::AwaitingConfirmation);

  // Timeout disabled at 0: nothing should fire.
  QTest::qWait(50);
  QCOMPARE(closedSpy.count(), 0);

  // Re-arm with a 1-second timeout via a fresh session.
  fixture.controller->cancelSession();
  QCOMPARE(closedSpy.count(), 1); // cancel closes the pending card
  fixture.llm.scriptedResponses = {toolCallResponse({{"call-2", "arm_vehicle", QJsonObject{}}}),
                                   textResponse("Timed out, not armed.")};
  fixture.controller->setConfirmationTimeoutSeconds(1);
  fixture.controller->submitTextCommand("arm the drone");
  QVERIFY(fixture.controller->state() == VoiceSessionState::AwaitingConfirmation);

  QTRY_VERIFY_WITH_TIMEOUT(closedSpy.count() == 2, 3000);
  QCOMPARE(fixture.uavApi.commandCount, 0); // never executed
  QVERIFY(fixture.controller->state() == VoiceSessionState::Idle);

  // A late confirm on the timed-out call must not execute anything.
  fixture.controller->confirmToolCall("call-2");
  QCOMPARE(fixture.uavApi.commandCount, 0);
}

QTEST_MAIN(VoiceControllerTests)
#include "VoiceControllerTests.moc"
