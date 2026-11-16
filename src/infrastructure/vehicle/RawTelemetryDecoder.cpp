#include "infrastructure/vehicle/RawTelemetryDecoder.h"
#include "infrastructure/vehicle/TelemetryUtils.h"

#include <QtCore/QByteArrayView>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <limits>

namespace e2c::infrastructure::vehicle {

namespace {

using application::vehicle::TelemetrySnapshot;

constexpr std::uint64_t kMaxFieldNumber = 0x1fffffffULL;
constexpr int kMaxGroupDepth = 64;

bool checkedIntCast(std::uint64_t value, int& out) {
  if (value > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
    return false;
  }

  out = static_cast<int>(value);
  return true;
}

bool checkedIntCast(std::int64_t value, int& out) {
  if (value < static_cast<std::int64_t>(std::numeric_limits<int>::min()) ||
      value > static_cast<std::int64_t>(std::numeric_limits<int>::max())) {
    return false;
  }

  out = static_cast<int>(value);
  return true;
}

bool readVarint(QByteArrayView data, qsizetype& offset, std::uint64_t& value) {
  value = 0;

  for (int shift = 0; shift < 64; shift += 7) {
    if (offset >= data.size()) {
      return false;
    }

    const auto byte = static_cast<std::uint8_t>(data[offset++]);
    if (shift == 63) {
      if ((byte & 0x80U) != 0U || (byte & 0x7fU) > 1U) {
        return false;
      }
    }
    value |= static_cast<std::uint64_t>(byte & 0x7fU) << shift;
    if ((byte & 0x80U) == 0U) {
      return true;
    }
  }

  return false;
}

bool readKey(QByteArrayView data, qsizetype& offset, int& fieldNumber, int& wireType) {
  std::uint64_t key = 0;
  if (!readVarint(data, offset, key)) {
    return false;
  }

  const std::uint64_t rawFieldNumber = key >> 3U;
  if (rawFieldNumber == 0 || rawFieldNumber > kMaxFieldNumber) {
    return false;
  }

  fieldNumber = static_cast<int>(rawFieldNumber);
  wireType = static_cast<int>(key & 0x07U);
  return true;
}

bool readLengthDelimited(QByteArrayView data, qsizetype& offset, QByteArrayView& value) {
  std::uint64_t size = 0;
  if (!readVarint(data, offset, size)) {
    return false;
  }

  if (size > static_cast<std::uint64_t>(data.size() - offset)) {
    return false;
  }

  value = data.sliced(offset, static_cast<qsizetype>(size));
  offset += static_cast<qsizetype>(size);
  return true;
}

bool readFixed32(QByteArrayView data, qsizetype& offset, std::uint32_t& value) {
  if (data.size() - offset < 4) {
    return false;
  }

  const auto* bytes = reinterpret_cast<const unsigned char*>(data.data() + offset);
  value = static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8U) |
          (static_cast<std::uint32_t>(bytes[2]) << 16U) |
          (static_cast<std::uint32_t>(bytes[3]) << 24U);
  offset += 4;
  return true;
}

bool readFixed64(QByteArrayView data, qsizetype& offset, std::uint64_t& value) {
  if (data.size() - offset < 8) {
    return false;
  }

  const auto* bytes = reinterpret_cast<const unsigned char*>(data.data() + offset);
  value = static_cast<std::uint64_t>(bytes[0]) | (static_cast<std::uint64_t>(bytes[1]) << 8U) |
          (static_cast<std::uint64_t>(bytes[2]) << 16U) |
          (static_cast<std::uint64_t>(bytes[3]) << 24U) |
          (static_cast<std::uint64_t>(bytes[4]) << 32U) |
          (static_cast<std::uint64_t>(bytes[5]) << 40U) |
          (static_cast<std::uint64_t>(bytes[6]) << 48U) |
          (static_cast<std::uint64_t>(bytes[7]) << 56U);
  offset += 8;
  return true;
}

float fixed32ToFloat(std::uint32_t value) {
  float result = 0.0f;
  std::memcpy(&result, &value, sizeof(result));
  return result;
}

double fixed64ToDouble(std::uint64_t value) {
  double result = 0.0;
  std::memcpy(&result, &value, sizeof(result));
  return result;
}

bool readFloatingPointValue(QByteArrayView data, qsizetype& offset, int wireType, double& value) {
  if (wireType == 5) {
    std::uint32_t fixed32 = 0;
    if (!readFixed32(data, offset, fixed32)) {
      return false;
    }
    value = fixed32ToFloat(fixed32);
    return true;
  }

  if (wireType == 1) {
    std::uint64_t fixed64 = 0;
    if (!readFixed64(data, offset, fixed64)) {
      return false;
    }
    value = fixed64ToDouble(fixed64);
    return true;
  }

  return false;
}

bool skipField(int fieldNumber, int wireType, QByteArrayView data, qsizetype& offset, int depth) {
  switch (wireType) {
  case 0: {
    std::uint64_t ignored = 0;
    return readVarint(data, offset, ignored);
  }
  case 1: {
    std::uint64_t ignored = 0;
    return readFixed64(data, offset, ignored);
  }
  case 2: {
    QByteArrayView ignored;
    return readLengthDelimited(data, offset, ignored);
  }
  case 3:
    if (depth >= kMaxGroupDepth) {
      return false;
    }
    while (offset < data.size()) {
      int nestedFieldNumber = 0;
      int nestedWireType = 0;
      if (!readKey(data, offset, nestedFieldNumber, nestedWireType)) {
        return false;
      }
      if (nestedWireType == 4) {
        return nestedFieldNumber == fieldNumber;
      }

      if (!skipField(nestedFieldNumber, nestedWireType, data, offset, depth + 1)) {
        return false;
      }
    }
    return false;
  case 4:
    return false;
  case 5: {
    std::uint32_t ignored = 0;
    return readFixed32(data, offset, ignored);
  }
  default:
    return false;
  }
}

bool skipUnknownField(int fieldNumber, int wireType, QByteArrayView data, qsizetype& offset) {
  return skipField(fieldNumber, wireType, data, offset, 0);
}

bool skipMismatchedField(int fieldNumber, int wireType, QByteArrayView data, qsizetype& offset) {
  if (wireType == 4) {
    return false;
  }

  return skipUnknownField(fieldNumber, wireType, data, offset);
}

bool parsePosition(QByteArrayView data, TelemetrySnapshot& snapshot) {
  qsizetype offset = 0;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return false;
    }

    double value = 0.0;
    switch (fieldNumber) {
    case 1:
      if (wireType != 1 && wireType != 5) {
        if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
          return false;
        }
        continue;
      }
      if (!readFloatingPointValue(data, offset, wireType, value)) {
        return false;
      }
      snapshot.latitudeDeg = value;
      break;
    case 2:
      if (wireType != 1 && wireType != 5) {
        if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
          return false;
        }
        continue;
      }
      if (!readFloatingPointValue(data, offset, wireType, value)) {
        return false;
      }
      snapshot.longitudeDeg = value;
      break;
    case 3:
      if (wireType != 1 && wireType != 5) {
        if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
          return false;
        }
        continue;
      }
      if (!readFloatingPointValue(data, offset, wireType, value)) {
        return false;
      }
      snapshot.absoluteAltitudeMeters = value;
      break;
    case 4:
      if (wireType != 1 && wireType != 5) {
        if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
          return false;
        }
        continue;
      }
      if (!readFloatingPointValue(data, offset, wireType, value)) {
        return false;
      }
      snapshot.relativeAltitudeMeters = value;
      break;
    case 5:
      if (wireType != 1 && wireType != 5) {
        if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
          return false;
        }
        continue;
      }
      if (!readFloatingPointValue(data, offset, wireType, value)) {
        return false;
      }
      snapshot.headingDeg = value;
      break;
    default:
      if (!skipUnknownField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      break;
    }
  }

  return true;
}

bool parseSpeed(QByteArrayView data, TelemetrySnapshot& snapshot) {
  qsizetype offset = 0;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return false;
    }

    if (wireType != 1 && wireType != 5) {
      if (!skipUnknownField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    double value = 0.0;
    if (!readFloatingPointValue(data, offset, wireType, value)) {
      return false;
    }
    switch (fieldNumber) {
    case 1:
      snapshot.groundSpeedMetersPerSecond = value;
      break;
    case 2:
      snapshot.airspeedMetersPerSecond = value;
      break;
    case 3:
      snapshot.xVelocityMetersPerSecond = value;
      break;
    case 4:
      snapshot.yVelocityMetersPerSecond = value;
      break;
    case 5:
      snapshot.zVelocityMetersPerSecond = value;
      break;
    default:
      break;
    }
  }

  return true;
}

bool parseBattery(QByteArrayView data, TelemetrySnapshot& snapshot) {
  qsizetype offset = 0;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return false;
    }

    if (wireType != 1 && wireType != 5) {
      if (!skipUnknownField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    double value = 0.0;
    if (!readFloatingPointValue(data, offset, wireType, value)) {
      return false;
    }
    if (fieldNumber == 1) {
      snapshot.voltageVolts = value;
    } else if (fieldNumber == 2) {
      snapshot.remainingPercent = value;
    }
  }

  return true;
}

bool parseGpsInfo(QByteArrayView data, TelemetrySnapshot& snapshot) {
  qsizetype offset = 0;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return false;
    }

    if (fieldNumber == 1 || fieldNumber == 2) {
      if (wireType == 0) {
        std::uint64_t value = 0;
        if (!readVarint(data, offset, value)) {
          return false;
        }

        int parsedValue = 0;
        if (!checkedIntCast(value, parsedValue)) {
          return false;
        }

        if (fieldNumber == 1) {
          snapshot.gpsFixType = parsedValue;
        } else {
          snapshot.satellites = parsedValue;
        }
        continue;
      }

      if (wireType == 2) {
        QByteArrayView bytes;
        if (!readLengthDelimited(data, offset, bytes)) {
          return false;
        }

        if (fieldNumber == 1) {
          if (const auto parsedFixType = parseCounterBytes(bytes); parsedFixType.has_value()) {
            snapshot.gpsFixType = *parsedFixType;
          }
        } else if (const auto parsedSatellites = parseCounterBytes(bytes);
                   parsedSatellites.has_value()) {
          snapshot.satellites = *parsedSatellites;
        }
        continue;
      }

      if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    if (fieldNumber != 3 && fieldNumber != 4) {
      if (!skipUnknownField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    if (wireType != 1 && wireType != 5) {
      if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    double value = 0.0;
    if (!readFloatingPointValue(data, offset, wireType, value)) {
      return false;
    }

    if (fieldNumber == 3) {
      snapshot.hdop = value;
    } else if (fieldNumber == 4) {
      snapshot.vdop = value;
    }
  }

  return true;
}

bool parseAttitude(QByteArrayView data, TelemetrySnapshot& snapshot) {
  qsizetype offset = 0;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return false;
    }

    if (fieldNumber < 1 || fieldNumber > 3) {
      if (!skipUnknownField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    if (wireType != 1 && wireType != 5) {
      if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    double value = 0.0;
    if (!readFloatingPointValue(data, offset, wireType, value)) {
      return false;
    }
    if (fieldNumber == 1) {
      snapshot.rollDeg = value;
    } else if (fieldNumber == 2) {
      snapshot.pitchDeg = value;
    } else if (fieldNumber == 3) {
      snapshot.yawDeg = value;
    }
  }

  return true;
}

bool parseStatusMessage(QByteArrayView data, TelemetrySnapshot& snapshot) {
  qsizetype offset = 0;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return false;
    }

    if (fieldNumber == 1) {
      if (wireType != 0) {
        if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
          return false;
        }
        continue;
      }

      std::uint64_t value = 0;
      if (!readVarint(data, offset, value)) {
        return false;
      }
      int severity = 0;
      if (!checkedIntCast(value, severity)) {
        return false;
      }
      snapshot.statusSeverity = severity;
      continue;
    }

    if (fieldNumber == 2) {
      if (wireType != 2) {
        if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
          return false;
        }
        continue;
      }

      QByteArrayView stringBytes;
      if (!readLengthDelimited(data, offset, stringBytes)) {
        return false;
      }
      snapshot.statusMessage = QByteArray(stringBytes.data(), stringBytes.size()).toStdString();
      continue;
    }

    if (!skipUnknownField(fieldNumber, wireType, data, offset)) {
      return false;
    }
  }

  return true;
}

bool parseLinkStatus(QByteArrayView data, TelemetrySnapshot& snapshot) {
  qsizetype offset = 0;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return false;
    }

    if (fieldNumber < 1 || fieldNumber > 3) {
      if (!skipUnknownField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    if (wireType != 0) {
      if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    std::uint64_t value = 0;
    if (!readVarint(data, offset, value)) {
      return false;
    }

    if (fieldNumber == 1) {
      snapshot.linkConnected = value != 0;
    } else if (fieldNumber == 2) {
      int rssi = 0;
      if (!checkedIntCast(value, rssi)) {
        return false;
      }
      snapshot.linkRssi = rssi;
    } else if (fieldNumber == 3) {
      int latencyMs = 0;
      if (!checkedIntCast(value, latencyMs)) {
        return false;
      }
      snapshot.linkLatencyMs = latencyMs;
    }
  }

  return true;
}

bool parseHomePosition(QByteArrayView data, TelemetrySnapshot& snapshot) {
  qsizetype offset = 0;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return false;
    }

    if (fieldNumber == 4) {
      std::uint64_t value = 0;
      if (wireType != 0 || !readVarint(data, offset, value)) {
        return false;
      }
      snapshot.homeValid = value != 0;
      continue;
    }

    if (fieldNumber < 1 || fieldNumber > 3) {
      if (!skipUnknownField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    if (wireType != 1 && wireType != 5) {
      if (!skipMismatchedField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      continue;
    }

    double value = 0.0;
    if (!readFloatingPointValue(data, offset, wireType, value)) {
      return false;
    }
    if (fieldNumber == 1) {
      snapshot.homeLatitudeDeg = value;
    } else if (fieldNumber == 2) {
      snapshot.homeLongitudeDeg = value;
    } else if (fieldNumber == 3) {
      snapshot.homeAltitudeMeters = value;
    }
  }

  return true;
}

bool parseTelemetry(QByteArrayView data, TelemetrySnapshot& snapshot) {
  qsizetype offset = 0;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return false;
    }

    switch (fieldNumber) {
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8: {
      QByteArrayView messageBytes;
      if (wireType != 2 || !readLengthDelimited(data, offset, messageBytes)) {
        return false;
      }

      switch (fieldNumber) {
      case 1:
        if (!parsePosition(messageBytes, snapshot)) {
          return false;
        }
        break;
      case 2:
        if (!parseSpeed(messageBytes, snapshot)) {
          return false;
        }
        break;
      case 3:
        if (!parseBattery(messageBytes, snapshot)) {
          return false;
        }
        break;
      case 4:
        if (!parseGpsInfo(messageBytes, snapshot)) {
          return false;
        }
        break;
      case 5:
        if (!parseAttitude(messageBytes, snapshot)) {
          return false;
        }
        break;
      case 6:
        if (!parseHomePosition(messageBytes, snapshot)) {
          return false;
        }
        break;
      case 7:
        if (!parseStatusMessage(messageBytes, snapshot)) {
          return false;
        }
        break;
      case 8:
        if (!parseLinkStatus(messageBytes, snapshot)) {
          return false;
        }
        break;
      default:
        break;
      }
      break;
    }
    case 9: {
      QByteArrayView stringBytes;
      if (wireType != 2 || !readLengthDelimited(data, offset, stringBytes)) {
        return false;
      }
      snapshot.flightMode = QByteArray(stringBytes.data(), stringBytes.size()).toStdString();
      break;
    }
    case 10: {
      std::uint64_t value = 0;
      if (wireType != 0 || !readVarint(data, offset, value)) {
        return false;
      }
      snapshot.armed = value != 0;
      break;
    }
    case 11: {
      std::uint64_t value = 0;
      if (wireType != 0 || !readVarint(data, offset, value)) {
        return false;
      }
      snapshot.timestampMs = value;
      break;
    }
    default:
      if (!skipUnknownField(fieldNumber, wireType, data, offset)) {
        return false;
      }
      break;
    }
  }

  return true;
}

} // namespace

std::optional<DecodedTelemetryStreamResponse>
decodeTelemetryStreamResponse(const QByteArray& payload) {
  DecodedTelemetryStreamResponse response;
  const QByteArrayView data(payload);

  qsizetype offset = 0;
  bool sawKnownField = false;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return std::nullopt;
    }

    switch (fieldNumber) {
    case 1: {
      std::uint64_t value = 0;
      if (wireType != 0 || !readVarint(data, offset, value)) {
        return std::nullopt;
      }
      response.success = value != 0;
      sawKnownField = true;
      break;
    }
    case 2: {
      QByteArrayView telemetryBytes;
      if (wireType != 2 || !readLengthDelimited(data, offset, telemetryBytes)) {
        return std::nullopt;
      }

      TelemetrySnapshot snapshot;
      snapshot.receivedAt = std::chrono::steady_clock::now();
      if (!parseTelemetry(telemetryBytes, snapshot)) {
        return std::nullopt;
      }
      response.telemetry = snapshot;
      sawKnownField = true;
      break;
    }
    case 3: {
      std::uint64_t value = 0;
      if (wireType != 0 || !readVarint(data, offset, value)) {
        return std::nullopt;
      }
      const std::int32_t protobufResultCode = static_cast<std::int32_t>(value);
      const std::int64_t signedValue = static_cast<std::int64_t>(protobufResultCode);
      int resultCode = 0;
      if (!checkedIntCast(signedValue, resultCode)) {
        return std::nullopt;
      }
      response.resultCode = resultCode;
      sawKnownField = true;
      break;
    }
    default:
      if (!skipUnknownField(fieldNumber, wireType, data, offset)) {
        return std::nullopt;
      }
      break;
    }
  }

  if (!sawKnownField) {
    return std::nullopt;
  }

  return response;
}

} // namespace e2c::infrastructure::vehicle
