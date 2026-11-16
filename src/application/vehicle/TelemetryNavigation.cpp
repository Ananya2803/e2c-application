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

} // namespace e2c::application::vehicle
