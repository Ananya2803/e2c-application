#include "infrastructure/vehicle/TelemetryUtils.h"

#include <QtCore/QString>

namespace e2c::infrastructure::vehicle {

int parseCounterBytes(QByteArrayView bytes) {
  if (bytes.isEmpty()) {
    return 0;
  }

  bool ok = false;
  const int textValue = QString::fromLatin1(bytes.data(), bytes.size()).trimmed().toInt(&ok);
  if (ok) {
    return textValue;
  }

  int rawValue = 0;
  for (const auto byte : bytes) {
    rawValue = (rawValue << 8) | static_cast<unsigned char>(byte);
  }
  return rawValue;
}

} // namespace e2c::infrastructure::vehicle
