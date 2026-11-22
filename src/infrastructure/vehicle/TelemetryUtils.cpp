#include "infrastructure/vehicle/TelemetryUtils.h"

#include <QtCore/QString>

#include <cstdint>
#include <limits>

namespace e2c::infrastructure::vehicle {

std::optional<int> parseCounterBytes(QByteArrayView bytes) {
  if (bytes.isEmpty()) {
    return std::nullopt;
  }

  bool ok = false;
  const int textValue = QString::fromLatin1(bytes.data(), bytes.size()).trimmed().toInt(&ok);
  if (ok) {
    return textValue;
  }

  if (bytes.size() > static_cast<qsizetype>(sizeof(std::uint64_t))) {
    return std::nullopt;
  }

  std::uint64_t rawValue = 0;
  for (const auto byte : bytes) {
    if (rawValue > (std::numeric_limits<std::uint64_t>::max() >> 8U)) {
      return std::nullopt;
    }
    rawValue = (rawValue << 8) | static_cast<unsigned char>(byte);
  }

  if (rawValue > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
    return std::nullopt;
  }

  return static_cast<int>(rawValue);
}

TelemetryStreamStartupState telemetryStreamStartupState(bool success, bool hasTelemetryData,
                                                        int resultCode) {
  // A frame is only valid when the server explicitly reports success. result_code
  // defaults to 0, so checking it alone lets a {success=false, result_code=0}
  // rejection masquerade as a healthy (pending/ready) stream.
  if (!success || resultCode != 0) {
    return TelemetryStreamStartupState::Rejected;
  }

  return hasTelemetryData ? TelemetryStreamStartupState::Ready
                          : TelemetryStreamStartupState::PendingFirstTelemetry;
}

bool shouldTryNextTelemetryMethodCandidate(grpc::StatusCode code) {
  // The candidates are alternative names for the same service on the same channel and
  // credentials. Only a status that proves the server recognised us and refuses the
  // call (UNAUTHENTICATED, PERMISSION_DENIED) is terminal: another name cannot fix it.
  // OK is not a failure and is handled by the caller. Everything else either says this
  // name is not served (UNIMPLEMENTED), may be transient (UNAVAILABLE, DEADLINE_EXCEEDED,
  // RESOURCE_EXHAUSTED, ABORTED, CANCELLED by the peer) or may come from a different
  // service revision behind another name (UNKNOWN, INTERNAL, NOT_FOUND, INVALID_ARGUMENT,
  // ...), so the remaining candidates are still worth trying.
  switch (code) {
  case grpc::StatusCode::OK:
  case grpc::StatusCode::UNAUTHENTICATED:
  case grpc::StatusCode::PERMISSION_DENIED:
    return false;
  default:
    return true;
  }
}

bool isMoreInformativeTelemetryHandshakeFailure(grpc::StatusCode candidate,
                                                grpc::StatusCode current) {
  // UNIMPLEMENTED only says that one candidate name is not served, which is expected
  // while probing. Any other failure says why a served name did not work.
  return current == grpc::StatusCode::UNIMPLEMENTED && candidate != grpc::StatusCode::UNIMPLEMENTED;
}

QString nativeGrpcTargetForEndpoint(const QUrl& endpoint) {
  const QString host = endpoint.host();
  if (host.contains(':')) {
    return QString("[%1]:%2").arg(host).arg(endpoint.port());
  }
  return QString("%1:%2").arg(host).arg(endpoint.port());
}

} // namespace e2c::infrastructure::vehicle
