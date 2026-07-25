#include "application/voice/VoiceCommandDispatcher.h"
#include "application/voice/VoiceToolCatalog.h"
#include "application/voice/VoiceToolRegistry.h"
#include "../helpers/VoiceTestFakes.h"

#include <QJsonObject>
#include <QtTest/QtTest>

#include <optional>

using e2c::application::voice::ToolCall;
using e2c::application::voice::ToolCriticality;
using e2c::application::voice::ToolResult;
using e2c::application::voice::VoiceCommandDispatcher;
using e2c::application::voice::VoiceToolRegistry;
using e2c::application::voice::registerVehicleTools;
using e2c::testhelpers::FakeAssetDirectory;
using e2c::testhelpers::FakeVehicleCommandApi;
using e2c::testhelpers::makeUavAsset;
using e2c::testhelpers::makeUsvAsset;

namespace {

struct DispatcherFixture {
  VoiceToolRegistry registry;
  FakeAssetDirectory assets;
  FakeVehicleCommandApi uavApi;
  std::optional<VoiceCommandDispatcher> dispatcher;

  DispatcherFixture() {
    registerVehicleTools(registry);
    assets.assets.push_back(makeUavAsset("FALCON-1", true));
    assets.apis["FALCON-1"] = &uavApi;
    dispatcher.emplace(registry, assets);
  }

  ToolResult dispatchAndWait(const ToolCall& call) {
    ToolResult captured;
    bool called = false;
    dispatcher->dispatch(call, nullptr, [&](ToolResult result) {
      captured = std::move(result);
      called = true;
    });
    if (!called) {
      captured = {call.id, false, "callback never fired"};
    }
    return captured;
  }
};

ToolCall makeCall(const QString& name, QJsonObject arguments = {}) {
  return {"call-1", name, std::move(arguments)};
}

} // namespace

class VoiceCommandDispatcherTests : public QObject {
  Q_OBJECT

private slots:
  void takeoffDispatchesWithAltitude();
  void missingRequiredArgumentIsRejected();
  void outOfRangeArgumentIsRejected();
  void wrongArgumentTypeIsRejected();
  void unknownToolIsRejected();
  void defaultCallsignResolvesToSelectedAsset();
  void callsignMatchingIgnoresCaseAndPunctuation();
  void unknownCallsignIsRejected();
  void unsupportedToolForAssetTypeIsRejected();
  void disconnectedVehicleIsRejected();
  void gotoLocationBuildsGeoPoint();
  void commandRejectionSurfacesMessage();
  void unknownToolIsClassifiedSafetyCritical();
  void summarizeUsesResolvedCallsign();
};

void VoiceCommandDispatcherTests::takeoffDispatchesWithAltitude() {
  DispatcherFixture fixture;
  const auto result =
      fixture.dispatchAndWait(makeCall("takeoff", {{"altitude_meters", 25.0}}));

  QVERIFY(result.ok);
  QCOMPARE(fixture.uavApi.lastCommand, QString("takeoff"));
  QCOMPARE(fixture.uavApi.lastAltitudeMeters, 25.0);
}

void VoiceCommandDispatcherTests::missingRequiredArgumentIsRejected() {
  DispatcherFixture fixture;
  const auto result = fixture.dispatchAndWait(makeCall("takeoff"));

  QVERIFY(!result.ok);
  QVERIFY(result.text.contains("altitude_meters"));
  QCOMPARE(fixture.uavApi.commandCount, 0);
}

void VoiceCommandDispatcherTests::outOfRangeArgumentIsRejected() {
  DispatcherFixture fixture;
  const auto result =
      fixture.dispatchAndWait(makeCall("takeoff", {{"altitude_meters", 5000.0}}));

  QVERIFY(!result.ok);
  QVERIFY(result.text.contains("at most"));
  QCOMPARE(fixture.uavApi.commandCount, 0);
}

void VoiceCommandDispatcherTests::wrongArgumentTypeIsRejected() {
  DispatcherFixture fixture;
  const auto result =
      fixture.dispatchAndWait(makeCall("takeoff", {{"altitude_meters", "high"}}));

  QVERIFY(!result.ok);
  QVERIFY(result.text.contains("number"));
  QCOMPARE(fixture.uavApi.commandCount, 0);
}

void VoiceCommandDispatcherTests::unknownToolIsRejected() {
  DispatcherFixture fixture;
  const auto result = fixture.dispatchAndWait(makeCall("self_destruct"));

  QVERIFY(!result.ok);
  QVERIFY(result.text.contains("Unknown tool"));
  QCOMPARE(fixture.uavApi.commandCount, 0);
}

void VoiceCommandDispatcherTests::defaultCallsignResolvesToSelectedAsset() {
  DispatcherFixture fixture;
  FakeVehicleCommandApi otherApi;
  fixture.assets.assets.push_back(makeUavAsset("EAGLE-2", false));
  fixture.assets.apis["EAGLE-2"] = &otherApi;

  const auto result = fixture.dispatchAndWait(makeCall("arm_vehicle"));

  QVERIFY(result.ok);
  QCOMPARE(fixture.uavApi.lastCommand, QString("arm"));
  QCOMPARE(otherApi.commandCount, 0);
}

void VoiceCommandDispatcherTests::callsignMatchingIgnoresCaseAndPunctuation() {
  DispatcherFixture fixture;
  const auto result =
      fixture.dispatchAndWait(makeCall("arm_vehicle", {{"callsign", "falcon 1"}}));

  QVERIFY(result.ok);
  QCOMPARE(fixture.uavApi.lastCommand, QString("arm"));
  QCOMPARE(fixture.uavApi.lastForce, false);
}

void VoiceCommandDispatcherTests::unknownCallsignIsRejected() {
  DispatcherFixture fixture;
  const auto result =
      fixture.dispatchAndWait(makeCall("arm_vehicle", {{"callsign", "GHOST-9"}}));

  QVERIFY(!result.ok);
  QVERIFY(result.text.contains("GHOST-9"));
  QCOMPARE(fixture.uavApi.commandCount, 0);
}

void VoiceCommandDispatcherTests::unsupportedToolForAssetTypeIsRejected() {
  DispatcherFixture fixture;
  FakeVehicleCommandApi usvApi;
  fixture.assets.assets.push_back(makeUsvAsset("BARGE-1", false));
  fixture.assets.apis["BARGE-1"] = &usvApi;

  const auto result = fixture.dispatchAndWait(
      makeCall("takeoff", {{"callsign", "BARGE-1"}, {"altitude_meters", 20.0}}));

  QVERIFY(!result.ok);
  QVERIFY(result.text.contains("not supported"));
  QCOMPARE(usvApi.commandCount, 0);
}

void VoiceCommandDispatcherTests::disconnectedVehicleIsRejected() {
  DispatcherFixture fixture;
  fixture.uavApi.connected = false;

  const auto result = fixture.dispatchAndWait(makeCall("arm_vehicle"));

  QVERIFY(!result.ok);
  QVERIFY(result.text.contains("not connected"));
  QCOMPARE(fixture.uavApi.commandCount, 0);
}

void VoiceCommandDispatcherTests::gotoLocationBuildsGeoPoint() {
  DispatcherFixture fixture;
  const auto result = fixture.dispatchAndWait(makeCall(
      "goto_location",
      {{"latitude", 18.5204}, {"longitude", 73.8567}, {"altitude_meters", 50.0}}));

  QVERIFY(result.ok);
  QCOMPARE(fixture.uavApi.lastCommand, QString("gotoLocation"));
  QCOMPARE(fixture.uavApi.lastTarget.latitude, 18.5204);
  QCOMPARE(fixture.uavApi.lastTarget.longitude, 73.8567);
  QCOMPARE(fixture.uavApi.lastTarget.altitudeMeters, 50.0);
}

void VoiceCommandDispatcherTests::commandRejectionSurfacesMessage() {
  DispatcherFixture fixture;
  fixture.uavApi.nextResult = {false, "pre-arm checks failed"};

  const auto result = fixture.dispatchAndWait(makeCall("arm_vehicle"));

  QVERIFY(!result.ok);
  QCOMPARE(result.text, QString("pre-arm checks failed"));
}

void VoiceCommandDispatcherTests::unknownToolIsClassifiedSafetyCritical() {
  DispatcherFixture fixture;
  QVERIFY(fixture.dispatcher->criticalityOf("self_destruct") ==
          ToolCriticality::SafetyCritical);
  QVERIFY(fixture.dispatcher->criticalityOf("get_vehicle_status") == ToolCriticality::Benign);
}

void VoiceCommandDispatcherTests::summarizeUsesResolvedCallsign() {
  DispatcherFixture fixture;
  const QString summary =
      fixture.dispatcher->summarize(makeCall("takeoff", {{"altitude_meters", 25.0}}));

  QVERIFY(summary.contains("TAKEOFF"));
  QVERIFY(summary.contains("FALCON-1"));
  QVERIFY(summary.contains("25"));
}

QTEST_MAIN(VoiceCommandDispatcherTests)
#include "VoiceCommandDispatcherTests.moc"
