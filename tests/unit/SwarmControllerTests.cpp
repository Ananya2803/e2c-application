#include "application/swarm/SwarmController.h"
#include "../helpers/VoiceTestFakes.h"

#include <QtTest/QtTest>

#include <array>
#include <map>

using e2c::application::swarm::SwarmAssetHandle;
using e2c::application::swarm::SwarmController;
using e2c::domain::swarm::SwarmDefinition;
using e2c::testhelpers::FakeVehicleCommandApi;

namespace {

e2c::application::vehicle::TelemetrySnapshot telemetry(double latitude, double longitude,
                                                       bool armed = true) {
  e2c::application::vehicle::TelemetrySnapshot value;
  value.latitudeDeg = latitude;
  value.longitudeDeg = longitude;
  value.absoluteAltitudeMeters = 100.0;
  value.relativeAltitudeMeters = 0.0;
  value.armed = armed;
  value.gpsFixType = 3;
  value.receivedAt = std::chrono::steady_clock::now();
  return value;
}

SwarmDefinition usvGroup() {
  SwarmDefinition value;
  value.id = "group-1";
  value.name = "Surface Alpha";
  value.assetTypeId = "usv";
  value.memberAssetIds = {"usv-1", "usv-2", "usv-3"};
  value.config = e2c::domain::swarm::defaultUsvBoidsConfig();
  return value;
}

} // namespace

class SwarmControllerTests : public QObject {
  Q_OBJECT

private slots:
  void createsAndRunsHomogeneousGroup();
  void rejectsDuplicateMembership();
  void rejectsStaleTelemetryAtStart();
  void commandRejectionFaultsAndHoldsGroup();
  void preparesUavGroupAtCommonMslAltitude();
};

void SwarmControllerTests::createsAndRunsHomogeneousGroup() {
  std::array<FakeVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  for (int index = 0; index < 3; ++index) {
    apis[index].telemetry = telemetry(12.0, 77.0 + index * 0.0001, false);
    const QString id = QString("usv-%1").arg(index + 1);
    assets[id] = {id, QString("BOAT-%1").arg(index + 1), "usv", &apis[index]};
  }
  SwarmController controller([&assets](const QString& id) -> std::optional<SwarmAssetHandle> {
    const auto it = assets.find(id);
    return it != assets.end() ? std::optional(it->second) : std::nullopt;
  });

  QString error;
  QVERIFY(controller.createGroup(usvGroup(), &error));
  QVERIFY(controller.setDestination("group-1", {12.01, 77.01, 0.0}, std::nullopt, &error));
  QVERIFY(controller.start("group-1", &error));
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Running);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("gotoLocation"));
  }

  controller.stop("group-1");
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Ready);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setHoldMode"));
  }
}

void SwarmControllerTests::rejectsDuplicateMembership() {
  std::array<FakeVehicleCommandApi, 4> apis;
  std::map<QString, SwarmAssetHandle> assets;
  for (int index = 0; index < 4; ++index) {
    apis[index].telemetry = telemetry(12.0, 77.0);
    const QString id = QString("usv-%1").arg(index + 1);
    assets[id] = {id, id, "usv", &apis[index]};
  }
  SwarmController controller([&assets](const QString& id) -> std::optional<SwarmAssetHandle> {
    const auto it = assets.find(id);
    return it != assets.end() ? std::optional(it->second) : std::nullopt;
  });

  QString error;
  QVERIFY(controller.createGroup(usvGroup(), &error));
  auto second = usvGroup();
  second.id = "group-2";
  second.name = "Surface Bravo";
  second.memberAssetIds = {"usv-1", "usv-3", "usv-4"};
  QVERIFY(!controller.createGroup(second, &error));
  QVERIFY(error.contains("already belongs"));
}

void SwarmControllerTests::rejectsStaleTelemetryAtStart() {
  std::array<FakeVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  for (int index = 0; index < 3; ++index) {
    apis[index].telemetry = telemetry(12.0, 77.0);
    apis[index].telemetry->receivedAt = std::chrono::steady_clock::now() - std::chrono::seconds(3);
    const QString id = QString("usv-%1").arg(index + 1);
    assets[id] = {id, id, "usv", &apis[index]};
  }
  SwarmController controller([&assets](const QString& id) -> std::optional<SwarmAssetHandle> {
    const auto it = assets.find(id);
    return it != assets.end() ? std::optional(it->second) : std::nullopt;
  });
  QString error;
  QVERIFY(controller.createGroup(usvGroup(), &error));
  QVERIFY(controller.setDestination("group-1", {12.01, 77.01, 0.0}, std::nullopt, &error));
  QVERIFY(!controller.start("group-1", &error));
  QVERIFY(error.contains("stale"));
}

void SwarmControllerTests::commandRejectionFaultsAndHoldsGroup() {
  std::array<FakeVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  for (int index = 0; index < 3; ++index) {
    apis[index].telemetry = telemetry(12.0, 77.0 + index * 0.0001);
    const QString id = QString("usv-%1").arg(index + 1);
    assets[id] = {id, id, "usv", &apis[index]};
  }
  SwarmController controller([&assets](const QString& id) -> std::optional<SwarmAssetHandle> {
    const auto it = assets.find(id);
    return it != assets.end() ? std::optional(it->second) : std::nullopt;
  });
  QString error;
  QVERIFY(controller.createGroup(usvGroup(), &error));
  QVERIFY(controller.setDestination("group-1", {12.01, 77.01, 0.0}, std::nullopt, &error));
  apis[0].nextResult = {false, "rejected"};
  QVERIFY(controller.start("group-1", &error));
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Faulted);
  QVERIFY(!controller.lastError("group-1").isEmpty());
}

void SwarmControllerTests::preparesUavGroupAtCommonMslAltitude() {
  std::array<FakeVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  for (int index = 0; index < 3; ++index) {
    auto value = telemetry(12.0, 77.0 + index * 0.0001, false);
    value.homeAltitudeMeters = 100.0;
    value.absoluteAltitudeMeters = 120.0;
    value.relativeAltitudeMeters = 0.0;
    apis[index].telemetry = value;
    const QString id = QString("uav-%1").arg(index + 1);
    assets[id] = {id, id, "uav", &apis[index]};
  }
  SwarmController controller([&assets](const QString& id) -> std::optional<SwarmAssetHandle> {
    const auto it = assets.find(id);
    return it != assets.end() ? std::optional(it->second) : std::nullopt;
  });

  SwarmDefinition group;
  group.id = "air-group";
  group.name = "Air Alpha";
  group.assetTypeId = "uav";
  group.memberAssetIds = {"uav-1", "uav-2", "uav-3"};
  group.config = e2c::domain::swarm::defaultUavBoidsConfig();
  QString error;
  QVERIFY(controller.createGroup(group, &error));
  QVERIFY(controller.setDestination("air-group", {12.01, 77.01, 0.0}, 120.0, &error));
  QVERIFY(controller.start("air-group", &error));
  QCOMPARE(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Preparing);
  for (const auto& api : apis) {
    QCOMPARE(api.lastAltitudeMeters, 20.0);
  }

  QTRY_COMPARE_WITH_TIMEOUT(controller.state("air-group"),
                            e2c::domain::swarm::SwarmRunState::Running, 1900);
}

QTEST_MAIN(SwarmControllerTests)
#include "SwarmControllerTests.moc"
