#include "application/swarm/SwarmController.h"
#include "application/vehicle/TelemetryNavigation.h"
#include "../helpers/VoiceTestFakes.h"

#include <QtTest/QtTest>
#include <QTimer>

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

class TrackingFakeVehicleCommandApi : public FakeVehicleCommandApi {
public:
  CommandResult setLandMode() override {
    landCalled = true;
    lastCommand = "setLandMode";
    ++commandCount;
    return nextResult;
  }

  bool landCalled = false;
};

class DelayedArmVehicleCommandApi : public FakeVehicleCommandApi {
public:
  void armAsync(bool force, QObject*, CommandCallback callback) override {
    lastForce = force;
    lastCommand = "arm";
    ++commandCount;
    pendingArm = std::move(callback);
  }

  CommandCallback pendingArm;
};

class TransientGotoVehicleCommandApi : public FakeVehicleCommandApi {
public:
  CommandResult gotoLocation(const e2c::domain::navigation::GeoPoint& targetLocation) override {
    lastTarget = targetLocation;
    lastCommand = "gotoLocation";
    ++commandCount;
    ++gotoAttempts;
    if (rejectionsRemaining > 0) {
      --rejectionsRemaining;
      return {false, "vehicle busy"};
    }
    return {true, "accepted"};
  }

  int rejectionsRemaining = 0;
  int gotoAttempts = 0;
};

} // namespace

class SwarmControllerTests : public QObject {
  Q_OBJECT

private slots:
  void createsAndRunsHomogeneousGroup();
  void destinationCompletionRequiresCenteredCentroid();
  void runningNoProgressFaultsAndHolds();
  void rejectsDuplicateMembership();
  void rejectsStaleTelemetryAtStart();
  void rejectsUnknownArmedState();
  void retriesTransientRollingGotoRejections();
  void commandRejectionFaultsAndHoldsGroup();
  void preparesUavGroupAtCommonRelativeAltitude();
  void groupTakeoffHoldsAltitudeAndGroupCommandsCoverFlightLifecycle();
  void landRejectsWhileAnotherGroupCommandIsPending();
  void uavRunDoesNotDependOnHomeMslAltitude();
  void disconnectedMemberDoesNotTurnCleanStopIntoFault();
  void returnToLaunchCanStartFromReady();
  void returnToLaunchCommandsEveryMemberAndCanBeHeld();
  void returnToLaunchCanStartAfterDestinationArrival();
  void returnToLaunchCompletesWhenMembersReachHome();
  void returnToLaunchRejectionFaultsAndHolds();
  void returnToLaunchUnavailableMemberFaultsAndHolds();
  void retryHoldRestoresRequestedCleanState();
  void retryHoldDoesNotAbandonPreparationRollback();
  void telemetryAltitudeFallbacks();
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
  QVERIFY(controller.isAssetControlled("usv-1"));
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

void SwarmControllerTests::destinationCompletionRequiresCenteredCentroid() {
  std::array<FakeVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  const e2c::domain::navigation::GeoPoint centroid{12.0, 77.0, 0.0};
  const auto destination = e2c::domain::swarm::unprojectFromLocalMeters({0.0, 5.0}, centroid, 0.0);
  for (int index = 0; index < 3; ++index) {
    apis[index].telemetry = telemetry(centroid.latitude, centroid.longitude);
    const QString id = QString("usv-%1").arg(index + 1);
    assets[id] = {id, id, "usv", &apis[index]};
  }
  SwarmController controller([&assets](const QString& id) -> std::optional<SwarmAssetHandle> {
    const auto it = assets.find(id);
    return it != assets.end() ? std::optional(it->second) : std::nullopt;
  });

  QString error;
  QVERIFY(controller.createGroup(usvGroup(), &error));
  QVERIFY(controller.setDestination("group-1", destination, std::nullopt, &error));
  QVERIFY(controller.start("group-1", &error));
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Running);

  for (auto& api : apis) {
    api.telemetry->latitudeDeg = destination.latitude;
    api.telemetry->longitudeDeg = destination.longitude;
    api.telemetry->xVelocityMetersPerSecond = 2.0;
    api.telemetry->yVelocityMetersPerSecond = 0.0;
    api.telemetry->receivedAt = std::chrono::steady_clock::now();
  }
  QTest::qWait(600);
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Running);

  QTimer centeredUpdates;
  connect(&centeredUpdates, &QTimer::timeout, [&apis]() {
    for (auto& api : apis) {
      api.telemetry->receivedAt = std::chrono::steady_clock::now();
    }
  });
  centeredUpdates.start(150);
  QTRY_COMPARE_WITH_TIMEOUT(controller.state("group-1"),
                            e2c::domain::swarm::SwarmRunState::Completed, 1500);
}

void SwarmControllerTests::runningNoProgressFaultsAndHolds() {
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

  auto group = usvGroup();
  group.config.runningNoProgressTimeoutSeconds = 1.0;
  QString error;
  QVERIFY(controller.createGroup(group, &error));
  QVERIFY(controller.setDestination("group-1", {12.01, 77.01, 0.0}, std::nullopt, &error));
  QVERIFY(controller.start("group-1", &error));
  QTimer telemetryUpdates;
  connect(&telemetryUpdates, &QTimer::timeout, [&apis]() {
    for (auto& api : apis) {
      api.telemetry->receivedAt = std::chrono::steady_clock::now();
    }
  });
  telemetryUpdates.start(200);
  QTRY_COMPARE_WITH_TIMEOUT(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Faulted,
                            2500);
  telemetryUpdates.stop();
  QVERIFY(controller.lastError("group-1").contains("no measurable progress"));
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

void SwarmControllerTests::rejectsUnknownArmedState() {
  std::array<FakeVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  for (int index = 0; index < 3; ++index) {
    apis[index].telemetry = telemetry(12.0, 77.0);
    apis[index].telemetry->armed.reset();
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
  QVERIFY(error.contains("Armed state"));
  for (const auto& api : apis) {
    QVERIFY(api.lastCommand != "arm");
  }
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
  QTRY_COMPARE_WITH_TIMEOUT(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Faulted,
                            1500);
  QVERIFY(!controller.lastError("group-1").isEmpty());
}

void SwarmControllerTests::retriesTransientRollingGotoRejections() {
  std::array<TransientGotoVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  for (int index = 0; index < 3; ++index) {
    apis[index].telemetry = telemetry(12.0, 77.0 + index * 0.0001);
    const QString id = QString("usv-%1").arg(index + 1);
    assets[id] = {id, id, "usv", &apis[index]};
  }
  apis[1].rejectionsRemaining = 2;

  SwarmController controller([&assets](const QString& id) -> std::optional<SwarmAssetHandle> {
    const auto it = assets.find(id);
    return it != assets.end() ? std::optional(it->second) : std::nullopt;
  });
  QString error;
  QVERIFY(controller.createGroup(usvGroup(), &error));
  QVERIFY(controller.setDestination("group-1", {12.01, 77.01, 0.0}, std::nullopt, &error));
  QVERIFY(controller.start("group-1", &error));

  QTRY_VERIFY_WITH_TIMEOUT(apis[1].gotoAttempts >= 3, 1000);
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Running);
  QVERIFY(controller.lastError("group-1").isEmpty());
  QTest::qWait(600);
  QCOMPARE(apis[0].gotoAttempts, 1);
}

void SwarmControllerTests::preparesUavGroupAtCommonRelativeAltitude() {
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
  QVERIFY(controller.setDestination("air-group", {12.01, 77.01, 0.0}, 10.0, &error));
  QVERIFY(controller.start("air-group", &error));
  QCOMPARE(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Preparing);
  for (const auto& api : apis) {
    QCOMPARE(api.lastAltitudeMeters, 10.0);
  }

  QTimer telemetryUpdates;
  connect(&telemetryUpdates, &QTimer::timeout, [&apis]() {
    for (auto& api : apis) {
      api.telemetry->relativeAltitudeMeters = 10.0;
      api.telemetry->receivedAt = std::chrono::steady_clock::now();
    }
  });
  telemetryUpdates.start(300);
  QTRY_COMPARE_WITH_TIMEOUT(controller.state("air-group"),
                            e2c::domain::swarm::SwarmRunState::Running, 2500);
}

void SwarmControllerTests::groupTakeoffHoldsAltitudeAndGroupCommandsCoverFlightLifecycle() {
  std::array<TrackingFakeVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  SwarmDefinition group;
  group.id = "air-group";
  group.name = "Air Alpha";
  group.assetTypeId = "uav";
  group.memberAssetIds = {"uav-1", "uav-2", "uav-3"};
  group.config = e2c::domain::swarm::defaultUavBoidsConfig();
  for (int index = 0; index < 3; ++index) {
    auto value = telemetry(12.0, 77.0 + index * 0.0001, false);
    value.homeAltitudeMeters = 100.0;
    value.absoluteAltitudeMeters = 100.0;
    value.relativeAltitudeMeters = 0.0;
    apis[index].telemetry = value;
    const QString id = QString("uav-%1").arg(index + 1);
    assets[id] = {id, id, "uav", &apis[index]};
  }
  SwarmController controller([&assets](const QString& id) -> std::optional<SwarmAssetHandle> {
    const auto it = assets.find(id);
    return it != assets.end() ? std::optional(it->second) : std::nullopt;
  });

  QString error;
  QVERIFY(controller.createGroup(group, &error));
  QVERIFY(controller.isAssetControlled("uav-1"));
  QVERIFY(controller.arm("air-group", &error));
  for (auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("arm"));
    api.telemetry->armed = true;
    api.telemetry->receivedAt = std::chrono::steady_clock::now();
  }

  QVERIFY(controller.takeoff("air-group", 20.0, &error));
  QCOMPARE(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Preparing);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("takeoff"));
    QCOMPARE(api.lastAltitudeMeters, 20.0);
  }

  QTimer telemetryUpdates;
  connect(&telemetryUpdates, &QTimer::timeout, [&apis]() {
    for (auto& api : apis) {
      api.telemetry->absoluteAltitudeMeters = 120.0;
      api.telemetry->relativeAltitudeMeters = 20.0;
      api.telemetry->receivedAt = std::chrono::steady_clock::now();
    }
  });
  telemetryUpdates.start(200);
  QTRY_COMPARE_WITH_TIMEOUT(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Ready,
                            3000);
  telemetryUpdates.stop();
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("gotoLocation"));
    QCOMPARE(api.lastTarget.altitudeMeters, 20.0);
    QVERIFY(!api.landCalled);
  }
  QVERIFY(controller.statusMessage("air-group").contains("Takeoff altitude reached"));

  QVERIFY(controller.setDestination("air-group", {12.0, 77.0001, 0.0}, 20.0, &error));
  QVERIFY(controller.start("air-group", &error));
  telemetryUpdates.start(200);
  QTRY_COMPARE_WITH_TIMEOUT(controller.state("air-group"),
                            e2c::domain::swarm::SwarmRunState::Completed, 3000);
  telemetryUpdates.stop();
  QVERIFY(controller.statusMessage("air-group").contains("Destination reached"));
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("gotoLocation"));
    QCOMPARE(api.lastTarget.altitudeMeters, 20.0);
    QVERIFY(!api.landCalled);
  }

  QVERIFY(controller.land("air-group", &error));
  for (auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setLandMode"));
    QVERIFY(api.landCalled);
    api.telemetry->absoluteAltitudeMeters = 100.0;
    api.telemetry->relativeAltitudeMeters = 0.0;
    api.telemetry->receivedAt = std::chrono::steady_clock::now();
  }
  QVERIFY(controller.disarm("air-group", &error));
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("disarm"));
  }
}

void SwarmControllerTests::landRejectsWhileAnotherGroupCommandIsPending() {
  std::array<DelayedArmVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  SwarmDefinition group;
  group.id = "air-group";
  group.name = "Air Alpha";
  group.assetTypeId = "uav";
  group.memberAssetIds = {"uav-1", "uav-2", "uav-3"};
  for (int index = 0; index < 3; ++index) {
    auto value = telemetry(12.0, 77.0 + index * 0.0001, false);
    value.homeAltitudeMeters = 100.0;
    value.relativeAltitudeMeters = 0.0;
    apis[index].telemetry = value;
    const QString id = QString("uav-%1").arg(index + 1);
    assets[id] = {id, id, "uav", &apis[index]};
  }
  SwarmController controller([&assets](const QString& id) -> std::optional<SwarmAssetHandle> {
    const auto it = assets.find(id);
    return it != assets.end() ? std::optional(it->second) : std::nullopt;
  });

  QString error;
  QVERIFY(controller.createGroup(group, &error));
  QVERIFY(controller.arm("air-group", &error));
  QCOMPARE(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Holding);
  QVERIFY(!controller.land("air-group", &error));
  QVERIFY(error.contains("progress"));
  for (auto& api : apis) {
    QVERIFY(static_cast<bool>(api.pendingArm));
    api.pendingArm({true, "accepted"});
  }
  QCOMPARE(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Ready);
}

void SwarmControllerTests::uavRunDoesNotDependOnHomeMslAltitude() {
  std::array<FakeVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  for (int index = 0; index < 3; ++index) {
    auto value = telemetry(12.0, 77.0 + index * 0.0001);
    value.homeAltitudeMeters.reset();
    value.absoluteAltitudeMeters.reset();
    value.relativeAltitudeMeters = 20.0;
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
  QString error;
  QVERIFY(controller.createGroup(group, &error));
  QVERIFY(controller.setDestination("air-group", {12.01, 77.01, 0.0}, 20.0, &error));
  QVERIFY(controller.start("air-group", &error));

  QTimer telemetryUpdates;
  connect(&telemetryUpdates, &QTimer::timeout, [&apis]() {
    for (auto& api : apis) {
      api.telemetry->receivedAt = std::chrono::steady_clock::now();
    }
  });
  telemetryUpdates.start(300);
  QTRY_COMPARE_WITH_TIMEOUT(controller.state("air-group"),
                            e2c::domain::swarm::SwarmRunState::Running, 2500);
  QTest::qWait(700);
  QCOMPARE(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Running);
  telemetryUpdates.stop();
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("gotoLocation"));
    QCOMPARE(api.lastTarget.altitudeMeters, 20.0);
  }
}

void SwarmControllerTests::disconnectedMemberDoesNotTurnCleanStopIntoFault() {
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
  QVERIFY(controller.start("group-1", &error));

  apis[0].connected = false;
  controller.stop("group-1");
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Ready);
  QVERIFY(controller.lastError("group-1").contains("disconnected"));

  apis[0].connected = true;
  controller.retryHold("group-1");
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Ready);
  QVERIFY(controller.lastError("group-1").isEmpty());
}

void SwarmControllerTests::returnToLaunchCanStartFromReady() {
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
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Ready);
  QVERIFY(controller.returnToLaunch("group-1", &error));
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Returning);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setReturnMode"));
  }
}

void SwarmControllerTests::returnToLaunchCommandsEveryMemberAndCanBeHeld() {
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
  QVERIFY(controller.start("group-1", &error));
  QVERIFY(controller.returnToLaunch("group-1", &error));
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Returning);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setReturnMode"));
  }

  controller.stop("group-1");
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Ready);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setHoldMode"));
  }
}

void SwarmControllerTests::returnToLaunchCanStartAfterDestinationArrival() {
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
  QVERIFY(controller.setDestination("group-1", {12.0, 77.0001, 0.0}, std::nullopt, &error));
  QVERIFY(controller.start("group-1", &error));
  QTimer telemetryUpdates;
  connect(&telemetryUpdates, &QTimer::timeout, [&apis]() {
    for (auto& api : apis) {
      api.telemetry->receivedAt = std::chrono::steady_clock::now();
    }
  });
  telemetryUpdates.start(150);
  QTRY_COMPARE_WITH_TIMEOUT(controller.state("group-1"),
                            e2c::domain::swarm::SwarmRunState::Completed, 1500);
  telemetryUpdates.stop();
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setHoldMode"));
  }

  QVERIFY(controller.returnToLaunch("group-1", &error));
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Returning);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setReturnMode"));
  }
}

void SwarmControllerTests::returnToLaunchCompletesWhenMembersReachHome() {
  std::array<FakeVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  for (int index = 0; index < 3; ++index) {
    const double longitude = 77.0 + index * 0.0001;
    auto value = telemetry(12.0, longitude);
    value.homeLatitudeDeg = 12.0;
    value.homeLongitudeDeg = longitude;
    value.homeValid = true;
    apis[index].telemetry = value;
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
  QVERIFY(controller.start("group-1", &error));
  QVERIFY(controller.returnToLaunch("group-1", &error));
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Completed);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setReturnMode"));
  }
}

void SwarmControllerTests::returnToLaunchRejectionFaultsAndHolds() {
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
  QVERIFY(controller.start("group-1", &error));
  apis[1].nextResult = {false, "return rejected"};
  QVERIFY(controller.returnToLaunch("group-1", &error));
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Faulted);
  QVERIFY(controller.lastError("group-1").contains("Return mode was rejected"));
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setHoldMode"));
  }
}

void SwarmControllerTests::returnToLaunchUnavailableMemberFaultsAndHolds() {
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
  QVERIFY(controller.start("group-1", &error));
  apis[0].connected = false;
  QVERIFY(!controller.returnToLaunch("group-1", &error));
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Faulted);
  QVERIFY(error.contains("disconnected"));
  QCOMPARE(apis[1].lastCommand, QString("setHoldMode"));
  QCOMPARE(apis[2].lastCommand, QString("setHoldMode"));
}

void SwarmControllerTests::retryHoldRestoresRequestedCleanState() {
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
  QVERIFY(controller.start("group-1", &error));

  apis[0].nextResult = {false, "hold rejected"};
  controller.stop("group-1");
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Faulted);
  QVERIFY(controller.lastError("group-1").contains("Hold was rejected"));

  apis[0].nextResult = {true, "accepted"};
  controller.retryHold("group-1");
  QCOMPARE(controller.state("group-1"), e2c::domain::swarm::SwarmRunState::Ready);
  QVERIFY(controller.lastError("group-1").isEmpty());
}

void SwarmControllerTests::retryHoldDoesNotAbandonPreparationRollback() {
  std::array<FakeVehicleCommandApi, 3> apis;
  std::map<QString, SwarmAssetHandle> assets;
  for (int index = 0; index < 3; ++index) {
    auto value = telemetry(12.0, 77.0 + index * 0.0001, false);
    value.homeAltitudeMeters = 100.0;
    value.absoluteAltitudeMeters = 100.0;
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
  QString error;
  QVERIFY(controller.createGroup(group, &error));
  QVERIFY(controller.setDestination("air-group", {12.01, 77.01, 0.0}, 20.0, &error));
  QVERIFY(controller.start("air-group", &error));
  QCOMPARE(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Preparing);

  for (auto& api : apis) {
    api.telemetry->absoluteAltitudeMeters = 105.0;
    api.telemetry->relativeAltitudeMeters = 5.0;
    api.telemetry->receivedAt = std::chrono::steady_clock::now();
  }
  controller.stop("air-group", "Preparation stopped by operator.");
  QCOMPARE(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Holding);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setLandMode"));
  }

  controller.retryHold("air-group");
  QCOMPARE(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Holding);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("setLandMode"));
  }

  for (auto& api : apis) {
    api.telemetry->absoluteAltitudeMeters = 100.0;
    api.telemetry->relativeAltitudeMeters = 0.0;
    api.telemetry->receivedAt = std::chrono::steady_clock::now();
  }
  QTRY_COMPARE_WITH_TIMEOUT(controller.state("air-group"), e2c::domain::swarm::SwarmRunState::Ready,
                            1000);
  for (const auto& api : apis) {
    QCOMPARE(api.lastCommand, QString("disarm"));
  }
}

void SwarmControllerTests::telemetryAltitudeFallbacks() {
  auto value = telemetry(12.0, 77.0);
  value.homeAltitudeMeters.reset();
  value.absoluteAltitudeMeters = 124.0;
  value.relativeAltitudeMeters = 24.0;

  QCOMPARE(e2c::application::vehicle::mslAltitudeMeters(value), std::optional(124.0));
  QCOMPARE(e2c::application::vehicle::relativeAltitudeMeters(value), std::optional(24.0));
}

QTEST_MAIN(SwarmControllerTests)
#include "SwarmControllerTests.moc"
