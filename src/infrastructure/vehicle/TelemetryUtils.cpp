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

QString nativeGrpcTargetForEndpoint(const QUrl& endpoint) {
  const QString host = endpoint.host();
  if (host.contains(':')) {
    return QString("[%1]:%2").arg(host).arg(endpoint.port());
  }
  return QString("%1:%2").arg(host).arg(endpoint.port());
}

} // namespace e2c::infrastructure::vehicle
