#include "application/voice/VoiceCommandController.h"

#include "application/voice/TranscriptCorrection.h"

#include <QJsonArray>
#include <QStringList>

namespace e2c::application::voice {

namespace {

QString describeAssetForPrompt(const VoiceAssetInfo& asset) {
  QStringList details;
  details << asset.assetTypeId;
  details << (asset.isConnected ? "connected" : "disconnected");
  if (asset.telemetry.has_value()) {
    const auto& telemetry = *asset.telemetry;
    if (telemetry.armed.has_value()) {
      details << (*telemetry.armed ? "armed" : "disarmed");
    }
    if (telemetry.flightMode.has_value()) {
      details << QString("mode %1").arg(QString::fromStdString(*telemetry.flightMode));
    }
    if (telemetry.relativeAltitudeMeters.has_value()) {
      details << QString("altitude %1 m").arg(*telemetry.relativeAltitudeMeters, 0, 'f', 1);
    }
    if (telemetry.remainingPercent.has_value()) {
      details << QString("battery %1%").arg(*telemetry.remainingPercent, 0, 'f', 0);
    }
    if (telemetry.latitudeDeg.has_value() && telemetry.longitudeDeg.has_value()) {
      details << QString("position %1, %2")
                     .arg(*telemetry.latitudeDeg, 0, 'f', 5)
                     .arg(*telemetry.longitudeDeg, 0, 'f', 5);
    }
  }
  return QString("- %1 (%2)").arg(asset.callsign, details.join(", "));
}

} // namespace

VoiceCommandController::VoiceCommandController(SpeechTranscriber& transcriber, LlmToolClient& llm,
                                               VoiceCommandDispatcher& dispatcher,
                                               AssetDirectory& assets,
                                               const VoiceToolRegistry& registry, QObject* parent)
    : QObject(parent), transcriber_(transcriber), llm_(llm), dispatcher_(dispatcher),
      assets_(assets), registry_(registry) {
  confirmationTimer_ = new QTimer(this);
  confirmationTimer_->setSingleShot(true);
  connect(confirmationTimer_, &QTimer::timeout, this,
          &VoiceCommandController::handleConfirmationTimeout);
}

void VoiceCommandController::setConfirmationTimeoutSeconds(int seconds) {
  confirmationTimeoutSeconds_ = seconds;
}

bool VoiceCommandController::isBusy() const {
  return state_ != VoiceSessionState::Idle && state_ != VoiceSessionState::Error;
}

void VoiceCommandController::setState(VoiceSessionState state) {
  if (state_ == state) {
    return;
  }
  state_ = state;
  emit stateChanged(state_);
}

void VoiceCommandController::submitTextCommand(const QString& text) {
  const QString trimmed = text.trimmed();
  if (trimmed.isEmpty() || isBusy()) {
    return;
  }
  startSession(trimmed);
}

void VoiceCommandController::beginPttSession() {
  if (isBusy()) {
    return;
  }
  ++sessionId_;
  setState(VoiceSessionState::Recording);
}

void VoiceCommandController::finishPttSession(std::vector<float> pcm16kMono) {
  if (state_ != VoiceSessionState::Recording) {
    return;
  }
  if (pcm16kMono.size() < 1600) { // Under ~0.1 s of audio: an accidental tap, not speech.
    setState(VoiceSessionState::Idle);
    return;
  }
  setState(VoiceSessionState::Transcribing);
  const int sessionId = sessionId_;
  transcriber_.transcribeAsync(
      std::move(pcm16kMono), this, [this, sessionId](TranscriptionResult result) {
        if (sessionId != sessionId_ || state_ != VoiceSessionState::Transcribing) {
          return;
        }
        if (!result.ok) {
          failSession(QString("Transcription failed: %1").arg(result.error));
          return;
        }
        const QString utterance = result.text.trimmed();
        if (utterance.isEmpty()) {
          failSession("Didn't catch that — no speech recognized.");
          return;
        }
        // Speech only: a typed command already spells the callsign the operator meant.
        startSession(snapCallsigns(utterance, knownCallsigns()));
      });
}

void VoiceCommandController::cancelSession() {
  ++sessionId_;
  transcriber_.cancel();
  closePendingConfirmation();
  pendingCalls_.clear();
  executed_.clear();
  conversation_.clear();
  setState(VoiceSessionState::Idle);
}

void VoiceCommandController::closePendingConfirmation() {
  confirmationTimer_->stop();
  if (awaitingConfirmation_.has_value()) {
    emit confirmationClosed(awaitingConfirmation_->id);
    awaitingConfirmation_.reset();
  }
}

void VoiceCommandController::startSession(const QString& utterance) {
  ++sessionId_;
  chatRounds_ = 0;
  pendingCalls_.clear();
  awaitingConfirmation_.reset();
  executed_.clear();
  conversation_.clear();
  conversation_.append({"system", buildSystemPrompt(), {}, {}});
  conversation_.append({"user", utterance, {}, {}});
  emit transcriptReady(utterance);
  setState(VoiceSessionState::Thinking);
  sendChat();
}

void VoiceCommandController::sendChat() {
  ++chatRounds_;
  const int sessionId = sessionId_;
  const QJsonArray tools = registry_.ollamaToolsJson(connectedActionIds());
  llm_.chat(conversation_, tools, this,
            [this, sessionId](ChatResponse response) { handleChatResponse(sessionId, response); });
}

void VoiceCommandController::handleChatResponse(int sessionId, const ChatResponse& response) {
  if (sessionId != sessionId_ || state_ != VoiceSessionState::Thinking) {
    return;
  }
  if (!response.ok) {
    failSession(QString("Assistant unavailable: %1").arg(response.error));
    return;
  }

  conversation_.append(response.message);

  if (!response.message.toolCalls.isEmpty() && chatRounds_ < kMaxChatRounds) {
    pendingCalls_ = response.message.toolCalls;
    executed_.clear();
    processNextToolCall();
    return;
  }

  if (!response.message.content.trimmed().isEmpty()) {
    emit assistantMessage(response.message.content.trimmed());
  }
  setState(VoiceSessionState::Idle);
}

void VoiceCommandController::processNextToolCall() {
  if (pendingCalls_.isEmpty()) {
    finishToolRound();
    return;
  }

  const ToolCall call = pendingCalls_.takeFirst();
  if (dispatcher_.criticalityOf(call.name) == ToolCriticality::SafetyCritical) {
    awaitingConfirmation_ = call;
    setState(VoiceSessionState::AwaitingConfirmation);
    if (confirmationTimeoutSeconds_ > 0) {
      confirmationTimer_->start(confirmationTimeoutSeconds_ * 1000);
    }
    emit confirmationRequired(call.id, dispatcher_.summarize(call));
    return;
  }
  executeToolCall(call);
}

void VoiceCommandController::confirmToolCall(const QString& callId) {
  if (!awaitingConfirmation_.has_value() || awaitingConfirmation_->id != callId) {
    return;
  }
  const ToolCall call = *awaitingConfirmation_;
  closePendingConfirmation();
  executeToolCall(call);
}

void VoiceCommandController::rejectToolCall(const QString& callId) {
  if (!awaitingConfirmation_.has_value() || awaitingConfirmation_->id != callId) {
    return;
  }
  const ToolCall call = *awaitingConfirmation_;
  closePendingConfirmation();
  executed_.append({call, {call.id, false, "Operator rejected this command."}});
  emit toolExecuted(dispatcher_.summarize(call), false, "Rejected by operator.");
  shortCircuitRemaining("The operator rejected the previous command; this was not executed.");
}

void VoiceCommandController::handleConfirmationTimeout() {
  if (!awaitingConfirmation_.has_value()) {
    return;
  }
  const ToolCall call = *awaitingConfirmation_;
  closePendingConfirmation();
  executed_.append({call, {call.id, false, "Confirmation timed out; command not executed."}});
  emit toolExecuted(dispatcher_.summarize(call), false, "Confirmation timed out.");
  shortCircuitRemaining("A previous command's confirmation timed out; this was not executed.");
}

void VoiceCommandController::executeToolCall(const ToolCall& call) {
  setState(VoiceSessionState::Executing);
  const int sessionId = sessionId_;
  dispatcher_.dispatch(call, this, [this, sessionId, call](ToolResult result) {
    if (sessionId != sessionId_) {
      return;
    }
    finishToolCall(call, result);
  });
}

void VoiceCommandController::finishToolCall(const ToolCall& call, const ToolResult& result) {
  executed_.append({call, result});
  emit toolExecuted(dispatcher_.summarize(call), result.ok, result.text);
  if (result.ok) {
    emit commandAccepted();
  }

  const bool critical = dispatcher_.criticalityOf(call.name) == ToolCriticality::SafetyCritical;
  if (!result.ok && critical) {
    shortCircuitRemaining("A previous command failed; this was not executed.");
    return;
  }
  processNextToolCall();
}

void VoiceCommandController::shortCircuitRemaining(const QString& reason) {
  while (!pendingCalls_.isEmpty()) {
    const ToolCall skipped = pendingCalls_.takeFirst();
    executed_.append({skipped, {skipped.id, false, reason}});
  }
  finishToolRound();
}

void VoiceCommandController::finishToolRound() {
  if (executed_.isEmpty()) {
    setState(VoiceSessionState::Idle);
    return;
  }

  for (const auto& [call, result] : executed_) {
    const QString outcome = result.ok ? QString("Success: %1").arg(result.text)
                                      : QString("Failed: %1").arg(result.text);
    conversation_.append({"tool", outcome, {}, call.name});
  }
  executed_.clear();

  if (chatRounds_ >= kMaxChatRounds) {
    setState(VoiceSessionState::Idle);
    return;
  }
  setState(VoiceSessionState::Thinking);
  sendChat();
}

void VoiceCommandController::failSession(const QString& error) {
  emit sessionFailed(error);
  setState(VoiceSessionState::Error);
}

QStringList VoiceCommandController::knownCallsigns() const {
  QStringList callsigns;
  for (const auto& asset : assets_.listAssets()) {
    callsigns.append(asset.callsign);
  }
  return callsigns;
}

QSet<QString> VoiceCommandController::connectedActionIds() const {
  QSet<QString> actionIds;
  for (const auto& asset : assets_.listAssets()) {
    if (asset.isConnected) {
      actionIds.unite(asset.supportedActionIds);
    }
  }
  return actionIds;
}

QString VoiceCommandController::buildSystemPrompt() const {
  QStringList lines;
  lines << "You are the voice command interface of a ground control station for unmanned "
           "vehicles. Operators speak short commands; you translate them into tool calls.";
  lines << "Rules:";
  lines << "- Only act through the provided tools. Never describe a command as done unless the "
           "tool result says so.";
  lines << "- If the operator's intent is ambiguous, or they reference a vehicle you don't see "
           "below, ask a clarifying question instead of calling a tool.";
  lines << "- Never invent coordinates, altitudes, or callsigns that the operator did not state.";
  lines << "- Keep spoken-style replies to one or two short sentences.";
  lines << "";

  const auto assets = assets_.listAssets();
  if (assets.empty()) {
    lines << "No vehicles are currently connected. Tell the operator that if they ask for "
             "anything.";
  } else {
    lines << "Connected vehicles:";
    QString selectedCallsign;
    for (const auto& asset : assets) {
      lines << describeAssetForPrompt(asset);
      if (asset.isSelected) {
        selectedCallsign = asset.callsign;
      }
    }
    if (!selectedCallsign.isEmpty()) {
      lines << QString("Currently selected vehicle: %1 — use it when the operator doesn't name "
                       "one.")
                   .arg(selectedCallsign);
    }
  }
  return lines.join('\n');
}

} // namespace e2c::application::voice
