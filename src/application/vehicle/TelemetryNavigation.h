#pragma once

#include "application/vehicle/VehicleCommandApi.h"

#include <optional>

namespace e2c::application::vehicle {

std::optional<double> mslAltitudeMeters(const TelemetrySnapshot& telemetry);
std::optional<double> relativeAltitudeMeters(const TelemetrySnapshot& telemetry);

// True only when the vehicle explicitly reports its home position as valid. An unknown
// (absent) homeValid is not treated as valid, so stale or default coordinates are ignored.
bool vehicleAssertsValidHome(const TelemetrySnapshot& telemetry);

} // namespace e2c::application::vehicle
