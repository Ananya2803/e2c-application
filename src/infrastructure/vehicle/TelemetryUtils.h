#pragma once

#include <QtCore/QByteArrayView>
#include <QtCore/QString>
#include <QtCore/QUrl>

#include <grpcpp/support/status_code_enum.h>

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

// Whether a telemetry stream attempt that failed with `code` before delivering any
// response should be retried with the next candidate method name.
bool shouldTryNextTelemetryMethodCandidate(grpc::StatusCode code);
// Whether a handshake failure with `candidate` explains the failure better than one
// with `current`, so it should be reported once every candidate has failed.
bool isMoreInformativeTelemetryHandshakeFailure(grpc::StatusCode candidate,
                                                grpc::StatusCode current);

// Converts an endpoint URL to the "host:port" target a native gRPC channel expects. IPv6 hosts
// (which QUrl::host() returns without brackets) are re-bracketed.
QString nativeGrpcTargetForEndpoint(const QUrl& endpoint);

} // namespace e2c::infrastructure::vehicle
