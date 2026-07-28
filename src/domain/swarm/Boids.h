#pragma once

#include "domain/navigation/GeoPoint.h"

#include <QString>

#include <optional>
#include <string>
#include <vector>

namespace e2c::domain::swarm {

struct Vector2 {
  double east = 0.0;
  double north = 0.0;
};

struct BoidsConfig {
  double separationDistanceMeters = 15.0;
  double maximumSpeedMetersPerSecond = 8.0;
  double maximumAccelerationMetersPerSecondSquared = 3.0;
  double arrivalRadiusMeters = 10.0;
  double lookAheadSeconds = 2.0;
  double separationWeight = 1.8;
  double alignmentWeight = 1.0;
  double cohesionWeight = 0.8;
  double destinationWeight = 1.2;

  double neighborRadiusMeters() const {
    return separationDistanceMeters * 4.0;
  }
};

enum class SwarmRunState {
  Ready,
  Preparing,
  Running,
  Holding,
  Completed,
  Faulted,
};

struct SwarmDefinition {
  QString id;
  QString name;
  QString assetTypeId;
  std::vector<QString> memberAssetIds;
  BoidsConfig config;
  std::optional<navigation::GeoPoint> destination;
  std::optional<double> commonAltitudeMslMeters;
};

struct BoidState {
  std::string id;
  navigation::GeoPoint position;
  Vector2 velocityMetersPerSecond;
};

struct BoidTarget {
  std::string id;
  navigation::GeoPoint location;
  Vector2 desiredVelocityMetersPerSecond;
};

BoidsConfig defaultUavBoidsConfig();
BoidsConfig defaultUsvBoidsConfig();

Vector2 projectToLocalMeters(const navigation::GeoPoint& point,
                             const navigation::GeoPoint& reference);
navigation::GeoPoint unprojectFromLocalMeters(const Vector2& local,
                                              const navigation::GeoPoint& reference,
                                              double altitudeMeters);

double distanceMeters(const navigation::GeoPoint& lhs, const navigation::GeoPoint& rhs);
double swarmCentroidDistanceMeters(const std::vector<BoidState>& states,
                                   const navigation::GeoPoint& destination);

std::vector<BoidTarget> computeBoidTargets(const std::vector<BoidState>& states,
                                           const navigation::GeoPoint& destination,
                                           const BoidsConfig& config, double deltaSeconds);

} // namespace e2c::domain::swarm
