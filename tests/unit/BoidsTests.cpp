#include "domain/swarm/Boids.h"
#include "domain/navigation/GeoMath.h"

#include <QtTest/QtTest>

#include <cmath>

namespace swarm = e2c::domain::swarm;
namespace navigation = e2c::domain::navigation;

class BoidsTests : public QObject {
  Q_OBJECT

private slots:
  void projectionRoundTripsAcrossDateLine();
  void separationPushesCoincidentMembersApart();
  void destinationPullsIsolatedMember();
  void destinationTranslatesFormationWithoutCollapsingOffsets();
  void destinationAtCentroidDoesNotPullMembersOntoMarker();
  void outlierBeyondNeighborRadiusSteersBackToFormation();
  void finalApproachSpeedFallsBelowPreviousMinimumFloor();
  void outputRespectsSpeedLimit();
  void inactiveSeparationDoesNotBrakeMovingMembers();
  void centroidDistanceUsesWrappedLongitude();
};

void BoidsTests::projectionRoundTripsAcrossDateLine() {
  const navigation::GeoPoint reference{10.0, 179.999, 0.0};
  const navigation::GeoPoint point{10.001, -179.999, 25.0};
  const auto local = swarm::projectToLocalMeters(point, reference);
  const auto restored = swarm::unprojectFromLocalMeters(local, reference, point.altitudeMeters);

  QVERIFY(std::abs(restored.latitude - point.latitude) < 1e-9);
  QVERIFY(std::abs(restored.longitude - point.longitude) < 1e-9);
  QCOMPARE(restored.altitudeMeters, point.altitudeMeters);
}

void BoidsTests::separationPushesCoincidentMembersApart() {
  auto config = swarm::defaultUavBoidsConfig();
  config.destinationWeight = 0.0;
  config.alignmentWeight = 0.0;
  config.cohesionWeight = 0.0;
  const navigation::GeoPoint position{12.0, 77.0, 20.0};
  const std::vector<swarm::BoidState> states = {
      {"a", position, {}},
      {"b", position, {}},
  };

  const auto targets = swarm::computeBoidTargets(states, position, config, 0.5);
  QCOMPARE(targets.size(), std::size_t{2});
  const auto firstOffset = swarm::projectToLocalMeters(targets[0].location, position);
  const auto secondOffset = swarm::projectToLocalMeters(targets[1].location, position);
  QVERIFY(std::hypot(firstOffset.east, firstOffset.north) > 0.0);
  QVERIFY(firstOffset.east * secondOffset.east + firstOffset.north * secondOffset.north < 0.0);
}

void BoidsTests::destinationPullsIsolatedMember() {
  const navigation::GeoPoint position{0.0, 0.0, 5.0};
  const navigation::GeoPoint destination{0.001, 0.0, 5.0};
  const auto targets = swarm::computeBoidTargets({{"solo", position, {}}}, destination,
                                                 swarm::defaultUsvBoidsConfig(), 0.5);

  QCOMPARE(targets.size(), std::size_t{1});
  const auto offset = swarm::projectToLocalMeters(targets.front().location, position);
  QVERIFY(offset.north > 0.0);
}

void BoidsTests::destinationTranslatesFormationWithoutCollapsingOffsets() {
  auto config = swarm::defaultUavBoidsConfig();
  config.separationWeight = 0.0;
  config.alignmentWeight = 0.0;
  config.cohesionWeight = 0.0;
  const navigation::GeoPoint centroid{0.0, 0.0, 20.0};
  const auto west = swarm::unprojectFromLocalMeters({-20.0, 0.0}, centroid, 20.0);
  const auto east = swarm::unprojectFromLocalMeters({20.0, 0.0}, centroid, 20.0);
  const auto destination = swarm::unprojectFromLocalMeters({0.0, 100.0}, centroid, 20.0);
  const std::vector<swarm::BoidState> states = {
      {"west", west, {}},
      {"east", east, {}},
  };

  const auto targets = swarm::computeBoidTargets(states, destination, config, 0.5);
  QCOMPARE(targets.size(), std::size_t{2});
  const auto westMovement = swarm::projectToLocalMeters(targets[0].location, west);
  const auto eastMovement = swarm::projectToLocalMeters(targets[1].location, east);

  QVERIFY(westMovement.north > 0.0);
  QVERIFY(eastMovement.north > 0.0);
  QVERIFY(std::abs(westMovement.east) < 1e-6);
  QVERIFY(std::abs(eastMovement.east) < 1e-6);
  QVERIFY(std::abs(westMovement.north - eastMovement.north) < 1e-6);
}

void BoidsTests::destinationAtCentroidDoesNotPullMembersOntoMarker() {
  auto config = swarm::defaultUavBoidsConfig();
  config.separationWeight = 0.0;
  config.alignmentWeight = 0.0;
  config.cohesionWeight = 0.0;
  const navigation::GeoPoint destination{0.0, 0.0, 20.0};
  const auto west = swarm::unprojectFromLocalMeters({-20.0, 0.0}, destination, 20.0);
  const auto east = swarm::unprojectFromLocalMeters({20.0, 0.0}, destination, 20.0);
  const std::vector<swarm::BoidState> states = {
      {"west", west, {}},
      {"east", east, {}},
  };

  const auto targets = swarm::computeBoidTargets(states, destination, config, 0.5);
  QCOMPARE(targets.size(), std::size_t{2});
  QVERIFY(navigation::distanceMeters(targets[0].location, west) < 1e-6);
  QVERIFY(navigation::distanceMeters(targets[1].location, east) < 1e-6);
}

void BoidsTests::outlierBeyondNeighborRadiusSteersBackToFormation() {
  auto config = swarm::defaultUavBoidsConfig();
  config.separationWeight = 0.0;
  config.alignmentWeight = 0.0;
  config.cohesionWeight = 0.0;
  config.destinationWeight = 0.0;
  const navigation::GeoPoint origin{0.0, 0.0, 20.0};
  const auto outlier = swarm::unprojectFromLocalMeters({120.0, 0.0}, origin, 20.0);
  const auto centroid = swarm::unprojectFromLocalMeters({40.0, 0.0}, origin, 20.0);
  const std::vector<swarm::BoidState> states = {
      {"a", origin, {}},
      {"b", origin, {}},
      {"outlier", outlier, {}},
  };

  QVERIFY(swarm::swarmMaximumRadiusMeters(states) > config.neighborRadiusMeters());
  const auto targets = swarm::computeBoidTargets(states, centroid, config, 0.5);
  QCOMPARE(targets.size(), std::size_t{3});
  const auto outlierMovement = swarm::projectToLocalMeters(targets[2].location, outlier);

  QVERIFY(outlierMovement.east < 0.0);
  QVERIFY(std::abs(outlierMovement.north) < 1e-6);
}

void BoidsTests::finalApproachSpeedFallsBelowPreviousMinimumFloor() {
  auto config = swarm::defaultUavBoidsConfig();
  config.maximumSpeedMetersPerSecond = 20.0;
  const navigation::GeoPoint position{0.0, 0.0, 20.0};
  const auto destination = swarm::unprojectFromLocalMeters({0.0, 1.0}, position, 20.0);

  const auto targets =
      swarm::computeBoidTargets({{"solo", position, {}}}, destination, config, 0.5);
  QCOMPARE(targets.size(), std::size_t{1});
  const double targetSpeed =
      navigation::distanceMeters(position, targets.front().location) / config.lookAheadSeconds;

  QVERIFY(targetSpeed > 0.0);
  QVERIFY(targetSpeed <= 0.21);
}

void BoidsTests::outputRespectsSpeedLimit() {
  auto config = swarm::defaultUsvBoidsConfig();
  const navigation::GeoPoint position{0.0, 0.0, 0.0};
  const auto targets =
      swarm::computeBoidTargets({{"fast", position, {100.0, 100.0}}}, {1.0, 1.0, 0.0}, config, 0.5);

  const auto offset = swarm::projectToLocalMeters(targets.front().location, position);
  const double targetSpeed = std::hypot(offset.east, offset.north) / config.lookAheadSeconds;
  QVERIFY(targetSpeed <= config.maximumSpeedMetersPerSecond + 1e-9);
}

void BoidsTests::inactiveSeparationDoesNotBrakeMovingMembers() {
  auto config = swarm::defaultUavBoidsConfig();
  config.alignmentWeight = 0.0;
  config.cohesionWeight = 0.0;
  config.destinationWeight = 0.0;
  const navigation::GeoPoint origin{0.0, 0.0, 0.0};
  const auto neighbor = swarm::unprojectFromLocalMeters({20.0, 0.0}, origin, 0.0);
  const std::vector<swarm::BoidState> states = {
      {"a", origin, {8.0, 0.0}},
      {"b", neighbor, {8.0, 0.0}},
  };

  const auto targets = swarm::computeBoidTargets(states, {0.0, 1.0, 0.0}, config, 0.5);
  const auto offset = swarm::projectToLocalMeters(targets.front().location, origin);
  const double speed = std::hypot(offset.east, offset.north) / config.lookAheadSeconds;
  QVERIFY(std::abs(speed - config.maximumSpeedMetersPerSecond) < 1e-6);
}

void BoidsTests::centroidDistanceUsesWrappedLongitude() {
  const std::vector<swarm::BoidState> states = {
      {"a", {0.0, 179.999, 0.0}, {}},
      {"b", {0.0, -179.999, 0.0}, {}},
  };
  QVERIFY(swarm::swarmCentroidDistanceMeters(states, {0.0, 180.0, 0.0}) < 1.0);
}

QTEST_MAIN(BoidsTests)
#include "BoidsTests.moc"
