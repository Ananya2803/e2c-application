#pragma once

#include "domain/navigation/GeoPoint.h"

#include <optional>
#include <string>
#include <string_view>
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
  double destinationCentroidToleranceMeters = 2.0;
  double runningNoProgressTimeoutSeconds = 30.0;
  double lookAheadSeconds = 2.0;
  double separationWeight = 1.8;
  double alignmentWeight = 1.0;
  double cohesionWeight = 0.8;
  double destinationWeight = 1.2;
  double outlierRecoveryWeight = 0.6;

  double neighborRadiusMeters() const {
    return separationDistanceMeters * 4.0;
  }
};

inline constexpr double kMinimumUavRelativeAltitudeMeters = 10.0;

enum class SwarmRunState {
  Ready,
  Preparing,
  Running,
  Returning,
  Holding,
  Completed,
  Faulted,
};

bool isActiveSwarmState(SwarmRunState state);
std::string_view swarmRunStateName(SwarmRunState state);

struct SwarmDefinition {
  std::string id;
  std::string name;
  std::string assetTypeId;
  std::vector<std::string> memberAssetIds;
  BoidsConfig config;
  std::optional<navigation::GeoPoint> destination;
  std::optional<double> commonRelativeAltitudeMeters;
};

struct BoidState {
  std::string id;
  navigation::GeoPoint position;
  Vector2 velocityMetersPerSecond;
};

struct BoidTarget {
  std::string id;
  navigation::GeoPoint location;
};

BoidsConfig defaultUavBoidsConfig();
BoidsConfig defaultUsvBoidsConfig();

Vector2 projectToLocalMeters(const navigation::GeoPoint& point,
                             const navigation::GeoPoint& reference);
navigation::GeoPoint unprojectFromLocalMeters(const Vector2& local,
                                              const navigation::GeoPoint& reference,
                                              double altitudeMeters);

double swarmCentroidDistanceMeters(const std::vector<BoidState>& states,
                                   const navigation::GeoPoint& destination);
double swarmMaximumRadiusMeters(const std::vector<BoidState>& states);

std::vector<BoidTarget> computeBoidTargets(const std::vector<BoidState>& states,
                                           const navigation::GeoPoint& destination,
                                           const BoidsConfig& config, double deltaSeconds);

} // namespace e2c::domain::swarm
