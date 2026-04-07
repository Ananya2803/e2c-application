#pragma once

#include "application/vehicle/VehicleCommandApi.h"

#include <QByteArray>

#include <optional>

namespace e2c::infrastructure::vehicle {

struct DecodedTelemetryStreamResponse {
  std::optional<bool> success;
  std::optional<int> resultCode;
  std::optional<application::vehicle::TelemetrySnapshot> telemetry;
};

std::optional<DecodedTelemetryStreamResponse>
decodeTelemetryStreamResponse(const QByteArray& payload);

} // namespace e2c::infrastructure::vehicle
