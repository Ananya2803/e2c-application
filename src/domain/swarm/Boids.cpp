#include "domain/swarm/Boids.h"
#include "domain/navigation/GeoMath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <numeric>

namespace e2c::domain::swarm {

namespace {

constexpr double kTiny = 1e-9;

Vector2 add(const Vector2& lhs, const Vector2& rhs) {
  return {lhs.east + rhs.east, lhs.north + rhs.north};
}

Vector2 subtract(const Vector2& lhs, const Vector2& rhs) {
  return {lhs.east - rhs.east, lhs.north - rhs.north};
}

Vector2 multiply(const Vector2& value, double scalar) {
  return {value.east * scalar, value.north * scalar};
}

double magnitude(const Vector2& value) {
  return std::hypot(value.east, value.north);
}

Vector2 clampMagnitude(const Vector2& value, double maximum) {
  const double length = magnitude(value);
  if (length <= maximum || length <= kTiny) {
    return value;
  }
  return multiply(value, maximum / length);
}

Vector2 desiredVelocityToward(const Vector2& direction, double maximumSpeed) {
  const double length = magnitude(direction);
  if (length <= kTiny) {
    return {};
  }
  return multiply(direction, maximumSpeed / length);
}

Vector2 steeringToward(const Vector2& direction, const Vector2& currentVelocity,
                       double maximumSpeed) {
  return subtract(desiredVelocityToward(direction, maximumSpeed), currentVelocity);
}

Vector2 deterministicCoincidentDirection(const std::string& lhs, const std::string& rhs) {
  const auto hashValue = std::hash<std::string>{}(lhs < rhs ? lhs + "|" + rhs : rhs + "|" + lhs);
  const double angle = static_cast<double>(hashValue % 3600U) * navigation::kPi / 1800.0;
  const double sign = lhs < rhs ? 1.0 : -1.0;
  return {std::cos(angle) * sign, std::sin(angle) * sign};
}

navigation::GeoPoint referenceForStates(const std::vector<BoidState>& states) {
  double latitudeSum = 0.0;
  double longitudeSinSum = 0.0;
  double longitudeCosSum = 0.0;
  for (const auto& state : states) {
    latitudeSum += state.position.latitude;
    longitudeSinSum += std::sin(navigation::degreesToRadians(state.position.longitude));
    longitudeCosSum += std::cos(navigation::degreesToRadians(state.position.longitude));
  }

  return {latitudeSum / static_cast<double>(states.size()),
          navigation::radiansToDegrees(std::atan2(longitudeSinSum, longitudeCosSum)), 0.0};
}

bool validConfig(const BoidsConfig& config, double deltaSeconds) {
  return std::isfinite(deltaSeconds) && deltaSeconds > 0.0 &&
         std::isfinite(config.separationDistanceMeters) && config.separationDistanceMeters > 0.0 &&
         std::isfinite(config.maximumSpeedMetersPerSecond) &&
         config.maximumSpeedMetersPerSecond > 0.0 &&
         std::isfinite(config.maximumAccelerationMetersPerSecondSquared) &&
         config.maximumAccelerationMetersPerSecondSquared > 0.0 &&
         std::isfinite(config.destinationCentroidToleranceMeters) &&
         config.destinationCentroidToleranceMeters > 0.0 &&
         std::isfinite(config.runningNoProgressTimeoutSeconds) &&
         config.runningNoProgressTimeoutSeconds > 0.0 && std::isfinite(config.lookAheadSeconds) &&
         config.lookAheadSeconds > 0.0;
}

} // namespace

bool isActiveSwarmState(SwarmRunState state) {
  return state == SwarmRunState::Preparing || state == SwarmRunState::Running ||
         state == SwarmRunState::Returning || state == SwarmRunState::Holding;
}

std::string_view swarmRunStateName(SwarmRunState state) {
  switch (state) {
  case SwarmRunState::Ready:
    return "Ready";
  case SwarmRunState::Preparing:
    return "Preparing";
  case SwarmRunState::Running:
    return "Running";
  case SwarmRunState::Returning:
    return "Returning";
  case SwarmRunState::Holding:
    return "Holding";
  case SwarmRunState::Completed:
    return "Completed";
  case SwarmRunState::Faulted:
    return "Faulted";
  }
  return "Unknown";
}

BoidsConfig defaultUavBoidsConfig() {
  return {};
}

BoidsConfig defaultUsvBoidsConfig() {
  BoidsConfig config;
  config.separationDistanceMeters = 8.0;
  config.maximumSpeedMetersPerSecond = 3.0;
  config.maximumAccelerationMetersPerSecondSquared = 1.0;
  config.arrivalRadiusMeters = 5.0;
  config.destinationCentroidToleranceMeters = 1.0;
  return config;
}

Vector2 projectToLocalMeters(const navigation::GeoPoint& point,
                             const navigation::GeoPoint& reference) {
  const double referenceLatitudeRadians = navigation::degreesToRadians(reference.latitude);
  return {navigation::degreesToRadians(
              navigation::wrappedLongitudeDeltaDegrees(point.longitude, reference.longitude)) *
              navigation::kEarthRadiusMeters * std::cos(referenceLatitudeRadians),
          navigation::degreesToRadians(point.latitude - reference.latitude) *
              navigation::kEarthRadiusMeters};
}

navigation::GeoPoint unprojectFromLocalMeters(const Vector2& local,
                                              const navigation::GeoPoint& reference,
                                              double altitudeMeters) {
  const double latitude = reference.latitude + navigation::radiansToDegrees(
                                                   local.north / navigation::kEarthRadiusMeters);
  const double longitudeScale = std::cos(navigation::degreesToRadians(reference.latitude));
  double longitude = reference.longitude;
  if (std::abs(longitudeScale) > kTiny) {
    longitude += navigation::radiansToDegrees(local.east /
                                              (navigation::kEarthRadiusMeters * longitudeScale));
  }
  longitude = std::fmod(longitude + 540.0, 360.0) - 180.0;
  return {latitude, longitude, altitudeMeters};
}

double swarmCentroidDistanceMeters(const std::vector<BoidState>& states,
                                   const navigation::GeoPoint& destination) {
  if (states.empty()) {
    return std::numeric_limits<double>::infinity();
  }
  const auto reference = referenceForStates(states);
  return magnitude(projectToLocalMeters(destination, reference));
}

double swarmMaximumRadiusMeters(const std::vector<BoidState>& states) {
  if (states.empty()) {
    return std::numeric_limits<double>::infinity();
  }
  const auto reference = referenceForStates(states);
  double maximumRadius = 0.0;
  for (const auto& state : states) {
    maximumRadius =
        std::max(maximumRadius, magnitude(projectToLocalMeters(state.position, reference)));
  }
  return maximumRadius;
}

std::vector<BoidTarget> computeBoidTargets(const std::vector<BoidState>& states,
                                           const navigation::GeoPoint& destination,
                                           const BoidsConfig& config, double deltaSeconds) {
  if (states.empty() || !validConfig(config, deltaSeconds)) {
    return {};
  }

  const auto reference = referenceForStates(states);
  const Vector2 destinationLocal = projectToLocalMeters(destination, reference);
  std::vector<Vector2> positions;
  positions.reserve(states.size());
  for (const auto& state : states) {
    positions.push_back(projectToLocalMeters(state.position, reference));
  }

  const double centroidDistance = magnitude(destinationLocal);
  const double slowdownRadius =
      std::max(config.arrivalRadiusMeters * 4.0, config.maximumSpeedMetersPerSecond * 5.0);
  const double speedScale = std::clamp(centroidDistance / slowdownRadius, 0.0, 1.0);
  const double approachMaxSpeed = config.maximumSpeedMetersPerSecond * speedScale;
  const double formationMaxSpeed = std::max(
      approachMaxSpeed, std::min(config.maximumSpeedMetersPerSecond,
                                 config.maximumAccelerationMetersPerSecondSquared * deltaSeconds));

  std::vector<BoidTarget> targets;
  targets.reserve(states.size());
  for (std::size_t index = 0; index < states.size(); ++index) {
    Vector2 separationDirection;
    Vector2 neighborVelocity;
    Vector2 neighborPosition;
    int neighborCount = 0;

    for (std::size_t otherIndex = 0; otherIndex < states.size(); ++otherIndex) {
      if (index == otherIndex) {
        continue;
      }
      const Vector2 away = subtract(positions[index], positions[otherIndex]);
      const double neighborDistance = magnitude(away);
      if (neighborDistance > config.neighborRadiusMeters()) {
        continue;
      }

      ++neighborCount;
      neighborVelocity = add(neighborVelocity, states[otherIndex].velocityMetersPerSecond);
      neighborPosition = add(neighborPosition, positions[otherIndex]);
      if (neighborDistance < config.separationDistanceMeters) {
        const Vector2 direction =
            neighborDistance <= kTiny
                ? deterministicCoincidentDirection(states[index].id, states[otherIndex].id)
                : multiply(away, 1.0 / neighborDistance);
        const double strength =
            (config.separationDistanceMeters - neighborDistance) / config.separationDistanceMeters;
        separationDirection = add(separationDirection, multiply(direction, strength));
      }
    }

    const Vector2 currentVelocity =
        clampMagnitude(states[index].velocityMetersPerSecond, config.maximumSpeedMetersPerSecond);
    Vector2 acceleration;
    if (magnitude(separationDirection) > kTiny) {
      acceleration =
          multiply(steeringToward(separationDirection, currentVelocity, formationMaxSpeed),
                   config.separationWeight);
    }

    if (neighborCount > 0) {
      const double inverseCount = 1.0 / static_cast<double>(neighborCount);
      neighborVelocity = multiply(neighborVelocity, inverseCount);
      neighborPosition = multiply(neighborPosition, inverseCount);
      acceleration = add(acceleration, multiply(subtract(neighborVelocity, currentVelocity),
                                                config.alignmentWeight));
      acceleration =
          add(acceleration, multiply(steeringToward(subtract(neighborPosition, positions[index]),
                                                    currentVelocity, formationMaxSpeed),
                                     config.cohesionWeight));
    }

    if (magnitude(positions[index]) > config.neighborRadiusMeters()) {
      acceleration = add(acceleration, multiply(steeringToward(multiply(positions[index], -1.0),
                                                               currentVelocity, formationMaxSpeed),
                                                config.outlierRecoveryWeight));
    }

    // Translate the formation toward the destination by steering every member with the same
    // centroid-to-destination vector. Steering each member directly at the destination would
    // collapse the formation onto the marker instead of placing the swarm around it.
    acceleration = add(acceleration,
                       multiply(steeringToward(destinationLocal, currentVelocity, approachMaxSpeed),
                                config.destinationWeight));
    acceleration = clampMagnitude(acceleration, config.maximumAccelerationMetersPerSecondSquared);
    const Vector2 desiredVelocity = clampMagnitude(
        add(currentVelocity, multiply(acceleration, deltaSeconds)), formationMaxSpeed);
    const Vector2 targetLocal =
        add(positions[index], multiply(desiredVelocity, config.lookAheadSeconds));

    targets.push_back(
        {states[index].id,
         unprojectFromLocalMeters(targetLocal, reference, states[index].position.altitudeMeters)});
  }
  return targets;
}

} // namespace e2c::domain::swarm
