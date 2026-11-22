#pragma once

#include <QtCore/QByteArrayView>
#include <QtCore/QString>
#include <QtCore/QUrl>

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

// Converts an endpoint URL to the "host:port" target a native gRPC channel expects. IPv6 hosts
// (which QUrl::host() returns without brackets) are re-bracketed.
QString nativeGrpcTargetForEndpoint(const QUrl& endpoint);

} // namespace e2c::infrastructure::vehicle
