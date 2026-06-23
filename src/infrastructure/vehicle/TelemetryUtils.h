#pragma once

#include <QtCore/QByteArrayView>

#include <optional>

namespace e2c::infrastructure::vehicle {

enum class TelemetryStreamStartupState {
  PendingFirstTelemetry,
  Ready,
  Rejected,
};

std::optional<int> parseCounterBytes(QByteArrayView bytes);
TelemetryStreamStartupState telemetryStreamStartupState(bool success, bool hasTelemetryData,
                                                        int resultCode);

} // namespace e2c::infrastructure::vehicle
