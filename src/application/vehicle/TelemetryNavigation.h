#pragma once

#include "application/vehicle/VehicleCommandApi.h"

#include <optional>

namespace e2c::application::vehicle {

std::optional<double> mslAltitudeMeters(const TelemetrySnapshot& telemetry);
std::optional<double> relativeAltitudeMeters(const TelemetrySnapshot& telemetry);

} // namespace e2c::application::vehicle
