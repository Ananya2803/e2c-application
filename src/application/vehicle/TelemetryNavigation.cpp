#include "application/vehicle/TelemetryNavigation.h"

#include <cmath>

namespace e2c::application::vehicle {

namespace {

bool finite(const std::optional<double>& value) {
  return value.has_value() && std::isfinite(*value);
}

} // namespace

std::optional<double> mslAltitudeMeters(const TelemetrySnapshot& telemetry) {
  if (finite(telemetry.absoluteAltitudeMeters)) {
    return telemetry.absoluteAltitudeMeters;
  }
  if (finite(telemetry.homeAltitudeMeters) && finite(telemetry.relativeAltitudeMeters)) {
    return *telemetry.homeAltitudeMeters + *telemetry.relativeAltitudeMeters;
  }
  return std::nullopt;
}

std::optional<double> relativeAltitudeMeters(const TelemetrySnapshot& telemetry) {
  if (finite(telemetry.relativeAltitudeMeters)) {
    return telemetry.relativeAltitudeMeters;
  }
  if (finite(telemetry.absoluteAltitudeMeters) && finite(telemetry.homeAltitudeMeters)) {
    return *telemetry.absoluteAltitudeMeters - *telemetry.homeAltitudeMeters;
  }
  return std::nullopt;
}

std::optional<double> homeMslAltitudeMeters(const TelemetrySnapshot& telemetry) {
  if (finite(telemetry.homeAltitudeMeters)) {
    return telemetry.homeAltitudeMeters;
  }
  if (finite(telemetry.absoluteAltitudeMeters) && finite(telemetry.relativeAltitudeMeters)) {
    return *telemetry.absoluteAltitudeMeters - *telemetry.relativeAltitudeMeters;
  }
  return std::nullopt;
}

std::optional<double> relativeAltitudeForMsl(const TelemetrySnapshot& telemetry,
                                             double targetMslAltitudeMeters) {
  if (!std::isfinite(targetMslAltitudeMeters)) {
    return std::nullopt;
  }
  const auto homeAltitude = homeMslAltitudeMeters(telemetry);
  return homeAltitude.has_value() ? std::optional(targetMslAltitudeMeters - *homeAltitude)
                                  : std::nullopt;
}

} // namespace e2c::application::vehicle
