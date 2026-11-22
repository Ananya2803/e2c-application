#include "application/fleet/FleetService.h"
#include "../helpers/VoiceTestFakes.h"

#include <QSignalSpy>
#include <QtTest/QtTest>

#include <chrono>
#include <memory>

using e2c::application::fleet::AssetLink;
using e2c::application::fleet::FleetService;
using e2c::application::fleet::LinkState;
using e2c::testhelpers::FakeVehicleCommandApi;

namespace {

AssetLink makeAsset(const QString& id, int sysId = 1) {
  AssetLink asset;
  asset.id = id;
  asset.callsign = id.toUpper();
  asset.assetTypeId = "uav";
  asset.sysId = sysId;
  asset.linkType = "TCP";
  asset.targetIp = "127.0.0.1";
  asset.port = 50050 + sysId;
  return asset;
}

// A steady clock the test moves by hand.
struct ManualClock {
  FleetService::Clock::time_point now = FleetService::Clock::time_point(std::chrono::hours(1));
  FleetService::ClockFunction function() {
    return [this]() { return now; };
  }
};

std::unique_ptr<FakeVehicleCommandApi> connectedApi() {
  auto api = std::make_unique<FakeVehicleCommandApi>();
  api->connected = true;
  return api;
}

LinkState linkStateArgument(const QList<QVariant>& arguments) {
  return qvariant_cast<LinkState>(arguments.at(1));
}

} // namespace

class FleetServiceTests : public QObject {
  Q_OBJECT

private slots:
  void addAssetKeepsInsertionOrderAndEmitsAdded();
  void addAssetRejectsMissingOrDuplicateIds();
  void addAssetDerivesInitialLinkState();
  void removeAssetReturnsTheEntryAndEmitsRemoved();
  void concurrentPendingConnectionsCompleteIndependently();
  void failedConnectionLeavesTheFleetUntouched();
  void refreshMovesLinkStateThroughLiveStaleAndLost();
  void refreshMarksDroppedClientLostAndRecovers();
  void updateVideoStreamEmitsAssetChangedOnlyOnChange();
};

void FleetServiceTests::addAssetKeepsInsertionOrderAndEmitsAdded() {
  FleetService service;
  QSignalSpy addedSpy(&service, &FleetService::assetAdded);

  QVERIFY(service.addAsset(makeAsset("alpha", 1)) != nullptr);
  QVERIFY(service.addAsset(makeAsset("bravo", 2), connectedApi()) != nullptr);

  QCOMPARE(service.assetCount(), 2);
  QCOMPARE(service.assets().at(0)->asset.id, QString("alpha"));
  QCOMPARE(service.assets().at(1)->asset.id, QString("bravo"));
  QCOMPARE(addedSpy.count(), 2);
  QCOMPARE(addedSpy.at(0).at(0).toString(), QString("alpha"));
  QCOMPARE(addedSpy.at(1).at(0).toString(), QString("bravo"));
  QVERIFY(service.find(QString("bravo")) != nullptr);
  QVERIFY(service.find(makeAsset("alpha", 1)) != nullptr);
  QVERIFY(service.find(QString("charlie")) == nullptr);
}

void FleetServiceTests::addAssetRejectsMissingOrDuplicateIds() {
  FleetService service;
  QSignalSpy addedSpy(&service, &FleetService::assetAdded);

  QVERIFY(service.addAsset(makeAsset(QString())) == nullptr);
  QVERIFY(service.addAsset(makeAsset("alpha")) != nullptr);
  QVERIFY(service.addAsset(makeAsset("alpha")) == nullptr);
  QVERIFY(service.beginConnection(makeAsset("alpha"), connectedApi()) == nullptr);

  QCOMPARE(service.assetCount(), 1);
  QCOMPARE(addedSpy.count(), 1);
}

void FleetServiceTests::addAssetDerivesInitialLinkState() {
  FleetService service;

  auto disconnected = std::make_unique<FakeVehicleCommandApi>();
  disconnected->connected = false;

  QCOMPARE(service.addAsset(makeAsset("udp", 1))->linkState, LinkState::Offline);
  QCOMPARE(service.addAsset(makeAsset("live", 2), connectedApi())->linkState, LinkState::Live);
  QCOMPARE(service.addAsset(makeAsset("down", 3), std::move(disconnected))->linkState,
           LinkState::Lost);
}

void FleetServiceTests::removeAssetReturnsTheEntryAndEmitsRemoved() {
  FleetService service;
  auto api = connectedApi();
  auto* rawApi = api.get();
  service.addAsset(makeAsset("alpha", 1), std::move(api));
  service.addAsset(makeAsset("bravo", 2));

  QSignalSpy removedSpy(&service, &FleetService::assetRemoved);
  // The service no longer lists the asset by the time observers hear about it.
  connect(&service, &FleetService::assetRemoved, this,
          [&service](const QString& assetId) { QVERIFY(service.find(assetId) == nullptr); });

  auto removed = service.removeAsset(makeAsset("alpha", 1));
  QVERIFY(removed != nullptr);
  QCOMPARE(removed->asset.id, QString("alpha"));
  QCOMPARE(removed->api.get(), rawApi);
  QCOMPARE(removedSpy.count(), 1);
  QCOMPARE(removedSpy.at(0).at(0).toString(), QString("alpha"));
  QCOMPARE(service.assetCount(), 1);

  QVERIFY(service.removeAsset(makeAsset("alpha", 1)) == nullptr);
  QCOMPARE(removedSpy.count(), 1);
}

void FleetServiceTests::concurrentPendingConnectionsCompleteIndependently() {
  FleetService service;
  QSignalSpy addedSpy(&service, &FleetService::assetAdded);
  QSignalSpy linkSpy(&service, &FleetService::linkStateChanged);

  e2c::application::platform::PlatformRuntimeHandle handle;
  handle.assetId = "bravo";
  handle.mavlinkHostPort = 14560;

  QVERIFY(service.beginConnection(makeAsset("alpha", 1), connectedApi()) != nullptr);
  QVERIFY(service.beginConnection(makeAsset("bravo", 2), connectedApi(), handle) != nullptr);
  QVERIFY(service.beginConnection(makeAsset("charlie", 3), connectedApi()) != nullptr);

  // Pending connections are tracked, but not part of the fleet yet.
  QCOMPARE(service.pendingConnections().size(), std::size_t{3});
  QCOMPARE(service.assetCount(), 0);
  QCOMPARE(addedSpy.count(), 0);
  QCOMPARE(service.findPending("bravo")->linkState, LinkState::Connecting);
  QCOMPARE(linkSpy.count(), 3);

  // They finish in any order.
  QVERIFY(service.completeConnection("bravo") != nullptr);
  QVERIFY(service.completeConnection("alpha") != nullptr);

  QCOMPARE(service.assetCount(), 2);
  QCOMPARE(service.pendingConnections().size(), std::size_t{1});
  QCOMPARE(service.find(QString("bravo"))->linkState, LinkState::Live);
  QCOMPARE(service.find(QString("bravo"))->platformRuntime->mavlinkHostPort, 14560);
  QCOMPARE(addedSpy.count(), 2);
  QCOMPARE(addedSpy.at(0).at(0).toString(), QString("bravo"));
  QCOMPARE(addedSpy.at(1).at(0).toString(), QString("alpha"));
  QCOMPARE(linkStateArgument(linkSpy.at(3)), LinkState::Live);

  QVERIFY(service.completeConnection("alpha") == nullptr);
}

void FleetServiceTests::failedConnectionLeavesTheFleetUntouched() {
  FleetService service;
  QSignalSpy addedSpy(&service, &FleetService::assetAdded);
  QSignalSpy linkSpy(&service, &FleetService::linkStateChanged);

  service.beginConnection(makeAsset("alpha", 1), connectedApi());
  auto failed = service.failConnection("alpha");

  QVERIFY(failed != nullptr);
  QCOMPARE(failed->linkState, LinkState::Failed);
  QVERIFY(failed->api != nullptr);
  QCOMPARE(service.assetCount(), 0);
  QVERIFY(service.pendingConnections().empty());
  QCOMPARE(addedSpy.count(), 0);
  QCOMPARE(linkSpy.count(), 2);
  QCOMPARE(linkStateArgument(linkSpy.at(1)), LinkState::Failed);

  // The id is free again for a retry.
  QVERIFY(service.beginConnection(makeAsset("alpha", 1), connectedApi()) != nullptr);
  QVERIFY(service.failConnection("missing") == nullptr);
}

void FleetServiceTests::refreshMovesLinkStateThroughLiveStaleAndLost() {
  ManualClock clock;
  FleetService service(clock.function());
  auto api = connectedApi();
  auto* rawApi = api.get();
  service.addAsset(makeAsset("alpha"), std::move(api));
  QSignalSpy linkSpy(&service, &FleetService::linkStateChanged);
  QSignalSpy refreshedSpy(&service, &FleetService::refreshed);

  // Connected but no telemetry yet: Live, and no age.
  service.refresh();
  QCOMPARE(service.find(QString("alpha"))->linkState, LinkState::Live);
  QVERIFY(!service.telemetryAge(*service.find(QString("alpha"))).has_value());
  QCOMPARE(linkSpy.count(), 0);
  QCOMPARE(refreshedSpy.count(), 1);

  e2c::application::vehicle::TelemetrySnapshot telemetry;
  telemetry.receivedAt = clock.now;
  rawApi->telemetry = telemetry;

  clock.now += FleetService::kStaleAfter - std::chrono::milliseconds(1);
  service.refresh();
  QCOMPARE(service.find(QString("alpha"))->linkState, LinkState::Live);
  QCOMPARE(*service.telemetryAge(*service.find(QString("alpha"))),
           FleetService::kStaleAfter - std::chrono::milliseconds(1));

  clock.now += std::chrono::milliseconds(1);
  service.refresh();
  QCOMPARE(service.find(QString("alpha"))->linkState, LinkState::Stale);

  clock.now = *telemetry.receivedAt + FleetService::kLostAfter;
  service.refresh();
  QCOMPARE(service.find(QString("alpha"))->linkState, LinkState::Lost);

  // Fresh telemetry brings it back.
  telemetry.receivedAt = clock.now;
  rawApi->telemetry = telemetry;
  service.refresh();
  QCOMPARE(service.find(QString("alpha"))->linkState, LinkState::Live);

  QCOMPARE(linkSpy.count(), 3);
  QCOMPARE(linkStateArgument(linkSpy.at(0)), LinkState::Stale);
  QCOMPARE(linkStateArgument(linkSpy.at(1)), LinkState::Lost);
  QCOMPARE(linkStateArgument(linkSpy.at(2)), LinkState::Live);
  QCOMPARE(refreshedSpy.count(), 5);
}

void FleetServiceTests::refreshMarksDroppedClientLostAndRecovers() {
  FleetService service;
  auto api = connectedApi();
  auto* rawApi = api.get();
  service.addAsset(makeAsset("alpha", 1), std::move(api));
  service.addAsset(makeAsset("udp", 2));
  QSignalSpy linkSpy(&service, &FleetService::linkStateChanged);

  rawApi->connected = false;
  service.refresh();
  QCOMPARE(service.find(QString("alpha"))->linkState, LinkState::Lost);
  QCOMPARE(service.find(QString("udp"))->linkState, LinkState::Offline);

  rawApi->connected = true;
  service.refresh();
  QCOMPARE(service.find(QString("alpha"))->linkState, LinkState::Live);
  QCOMPARE(linkSpy.count(), 2);
  QCOMPARE(linkSpy.at(0).at(0).toString(), QString("alpha"));
}

void FleetServiceTests::updateVideoStreamEmitsAssetChangedOnlyOnChange() {
  FleetService service;
  service.addAsset(makeAsset("alpha"));
  QSignalSpy changedSpy(&service, &FleetService::assetChanged);

  QVERIFY(service.updateVideoStream("alpha", "  srt://relay:9000  "));
  QCOMPARE(service.find(QString("alpha"))->asset.videoStreamUrl, QString("srt://relay:9000"));
  QCOMPARE(changedSpy.count(), 1);

  QVERIFY(service.updateVideoStream("alpha", "srt://relay:9000"));
  QCOMPARE(changedSpy.count(), 1);

  QVERIFY(!service.updateVideoStream("missing", "srt://relay:9000"));
  QCOMPARE(changedSpy.count(), 1);
}

QTEST_GUILESS_MAIN(FleetServiceTests)
#include "FleetServiceTests.moc"
