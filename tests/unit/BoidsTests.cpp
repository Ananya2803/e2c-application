#include "domain/swarm/Boids.h"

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
