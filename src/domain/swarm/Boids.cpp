#include "domain/swarm/Boids.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <numeric>

namespace e2c::domain::swarm {

namespace {

constexpr double kEarthRadiusMeters = 6378137.0;
constexpr double kPi = 3.14159265358979323846;
constexpr double kTiny = 1e-9;

double radians(double degrees) {
  return degrees * kPi / 180.0;
}

double degrees(double radiansValue) {
  return radiansValue * 180.0 / kPi;
}

double wrappedLongitudeDeltaDeg(double longitude, double referenceLongitude) {
  double delta = std::fmod(longitude - referenceLongitude + 540.0, 360.0) - 180.0;
  if (delta == -180.0 && longitude - referenceLongitude > 0.0) {
    delta = 180.0;
  }
  return delta;
}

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
  const double angle = static_cast<double>(hashValue % 3600U) * kPi / 1800.0;
  const double sign = lhs < rhs ? 1.0 : -1.0;
  return {std::cos(angle) * sign, std::sin(angle) * sign};
}

navigation::GeoPoint referenceForStates(const std::vector<BoidState>& states) {
  double latitudeSum = 0.0;
  double longitudeSinSum = 0.0;
  double longitudeCosSum = 0.0;
  for (const auto& state : states) {
    latitudeSum += state.position.latitude;
    longitudeSinSum += std::sin(radians(state.position.longitude));
    longitudeCosSum += std::cos(radians(state.position.longitude));
  }

  return {latitudeSum / static_cast<double>(states.size()),
          degrees(std::atan2(longitudeSinSum, longitudeCosSum)), 0.0};
}

bool validConfig(const BoidsConfig& config, double deltaSeconds) {
  return std::isfinite(deltaSeconds) && deltaSeconds > 0.0 &&
         std::isfinite(config.separationDistanceMeters) && config.separationDistanceMeters > 0.0 &&
         std::isfinite(config.maximumSpeedMetersPerSecond) &&
         config.maximumSpeedMetersPerSecond > 0.0 &&
         std::isfinite(config.maximumAccelerationMetersPerSecondSquared) &&
         config.maximumAccelerationMetersPerSecondSquared > 0.0 &&
         std::isfinite(config.lookAheadSeconds) && config.lookAheadSeconds > 0.0;
}

} // namespace

BoidsConfig defaultUavBoidsConfig() {
  return {};
}

BoidsConfig defaultUsvBoidsConfig() {
  BoidsConfig config;
  config.separationDistanceMeters = 8.0;
  config.maximumSpeedMetersPerSecond = 3.0;
  config.maximumAccelerationMetersPerSecondSquared = 1.0;
  config.arrivalRadiusMeters = 5.0;
  return config;
}

Vector2 projectToLocalMeters(const navigation::GeoPoint& point,
                             const navigation::GeoPoint& reference) {
  const double referenceLatitudeRadians = radians(reference.latitude);
  return {radians(wrappedLongitudeDeltaDeg(point.longitude, reference.longitude)) *
              kEarthRadiusMeters * std::cos(referenceLatitudeRadians),
          radians(point.latitude - reference.latitude) * kEarthRadiusMeters};
}

navigation::GeoPoint unprojectFromLocalMeters(const Vector2& local,
                                              const navigation::GeoPoint& reference,
                                              double altitudeMeters) {
  const double latitude = reference.latitude + degrees(local.north / kEarthRadiusMeters);
  const double longitudeScale = std::cos(radians(reference.latitude));
  double longitude = reference.longitude;
  if (std::abs(longitudeScale) > kTiny) {
    longitude += degrees(local.east / (kEarthRadiusMeters * longitudeScale));
  }
  longitude = std::fmod(longitude + 540.0, 360.0) - 180.0;
  return {latitude, longitude, altitudeMeters};
}

double distanceMeters(const navigation::GeoPoint& lhs, const navigation::GeoPoint& rhs) {
  const double latitude1 = radians(lhs.latitude);
  const double latitude2 = radians(rhs.latitude);
  const double latitudeDelta = latitude2 - latitude1;
  const double longitudeDelta = radians(wrappedLongitudeDeltaDeg(rhs.longitude, lhs.longitude));
  const double a = std::sin(latitudeDelta / 2.0) * std::sin(latitudeDelta / 2.0) +
                   std::cos(latitude1) * std::cos(latitude2) * std::sin(longitudeDelta / 2.0) *
                       std::sin(longitudeDelta / 2.0);
  return 2.0 * kEarthRadiusMeters * std::asin(std::min(1.0, std::sqrt(a)));
}

double swarmCentroidDistanceMeters(const std::vector<BoidState>& states,
                                   const navigation::GeoPoint& destination) {
  if (states.empty()) {
    return std::numeric_limits<double>::infinity();
  }
  const auto reference = referenceForStates(states);
  return magnitude(projectToLocalMeters(destination, reference));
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
  const double speedScale = std::clamp(centroidDistance / slowdownRadius, 0.15, 1.0);
  const double effectiveMaxSpeed = config.maximumSpeedMetersPerSecond * speedScale;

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
    Vector2 acceleration =
        multiply(steeringToward(separationDirection, currentVelocity, effectiveMaxSpeed),
                 config.separationWeight);

    if (neighborCount > 0) {
      const double inverseCount = 1.0 / static_cast<double>(neighborCount);
      neighborVelocity = multiply(neighborVelocity, inverseCount);
      neighborPosition = multiply(neighborPosition, inverseCount);
      acceleration = add(acceleration, multiply(subtract(neighborVelocity, currentVelocity),
                                                config.alignmentWeight));
      acceleration =
          add(acceleration, multiply(steeringToward(subtract(neighborPosition, positions[index]),
                                                    currentVelocity, effectiveMaxSpeed),
                                     config.cohesionWeight));
    }

    acceleration =
        add(acceleration, multiply(steeringToward(subtract(destinationLocal, positions[index]),
                                                  currentVelocity, effectiveMaxSpeed),
                                   config.destinationWeight));
    acceleration = clampMagnitude(acceleration, config.maximumAccelerationMetersPerSecondSquared);
    const Vector2 desiredVelocity = clampMagnitude(
        add(currentVelocity, multiply(acceleration, deltaSeconds)), effectiveMaxSpeed);
    const Vector2 targetLocal =
        add(positions[index], multiply(desiredVelocity, config.lookAheadSeconds));

    targets.push_back(
        {states[index].id,
         unprojectFromLocalMeters(targetLocal, reference, states[index].position.altitudeMeters),
         desiredVelocity});
  }
  return targets;
}

} // namespace e2c::domain::swarm
