#include "infrastructure/vehicle/RawTelemetryDecoder.h"
#include "infrastructure/vehicle/TelemetryUtils.h"

#include <QtCore/QByteArrayView>

#include <array>
#include <chrono>
#include <cstddef>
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
// One field of a message, positioned just after its key. The read* methods consume the payload
// when the wire type matches the field's declared type and otherwise skip it as a mismatched
// field; the expect* methods treat any other wire type as malformed input.
struct Field {
  QByteArrayView data;
  qsizetype& offset;
  int number;
  int wireType;

  bool skip() {
    return skipUnknownField(number, wireType, data, offset);
  }

  bool skipMismatched() {
    return skipMismatchedField(number, wireType, data, offset);
  }

  bool readDouble(std::optional<double>& target) {
    if (wireType != 1 && wireType != 5) {
      return skipMismatched();
    }
    double value = 0.0;
    if (!readFloatingPointValue(data, offset, wireType, value)) {
      return false;
    }
    target = value;
    return true;
  }

  bool readInt(std::optional<int>& target) {
    if (wireType != 0) {
      return skipMismatched();
    }
    std::uint64_t value = 0;
    int parsedValue = 0;
    if (!readVarint(data, offset, value) || !checkedIntCast(value, parsedValue)) {
      return false;
    }
    target = parsedValue;
    return true;
  }

  bool readBool(std::optional<bool>& target) {
    if (wireType != 0) {
      return skipMismatched();
    }
    std::uint64_t value = 0;
    if (!readVarint(data, offset, value)) {
      return false;
    }
    target = value != 0;
    return true;
  }

  bool readString(std::optional<std::string>& target) {
    if (wireType != 2) {
      return skipMismatched();
    }
    QByteArrayView bytes;
    if (!readLengthDelimited(data, offset, bytes)) {
      return false;
    }
    target = QByteArray(bytes.data(), bytes.size()).toStdString();
    return true;
  }

  bool expectVarint(std::uint64_t& value) {
    return wireType == 0 && readVarint(data, offset, value);
  }

  bool expectLengthDelimited(QByteArrayView& value) {
    return wireType == 2 && readLengthDelimited(data, offset, value);
  }
};

// Walks every field of a message, handing each to `handler`. Fails on a malformed key or as soon
// as the handler reports malformed input.
template <typename Handler> bool forEachField(QByteArrayView data, Handler&& handler) {
  qsizetype offset = 0;
  while (offset < data.size()) {
    int fieldNumber = 0;
    int wireType = 0;
    if (!readKey(data, offset, fieldNumber, wireType)) {
      return false;
    }

    Field field{data, offset, fieldNumber, wireType};
    if (!handler(field)) {
      return false;
    }
  }

  return true;
}

using DoubleMember = std::optional<double> TelemetrySnapshot::*;

// Decodes a message whose fields 1..N are all float/double, mapped in order to `members`.
template <std::size_t N>
bool parseDoubleMessage(QByteArrayView data, TelemetrySnapshot& snapshot,
                        const std::array<DoubleMember, N>& members) {
  return forEachField(data, [&](Field& field) {
    if (field.number < 1 || static_cast<std::size_t>(field.number) > N) {
      return field.skip();
    }
    return field.readDouble(snapshot.*members[static_cast<std::size_t>(field.number) - 1]);
  });
}

bool parsePosition(QByteArrayView data, TelemetrySnapshot& snapshot) {
  return parseDoubleMessage<5>(data, snapshot,
                               {&TelemetrySnapshot::latitudeDeg, &TelemetrySnapshot::longitudeDeg,
                                &TelemetrySnapshot::absoluteAltitudeMeters,
                                &TelemetrySnapshot::relativeAltitudeMeters,
                                &TelemetrySnapshot::headingDeg});
}

bool parseSpeed(QByteArrayView data, TelemetrySnapshot& snapshot) {
  return parseDoubleMessage<5>(
      data, snapshot,
      {&TelemetrySnapshot::groundSpeedMetersPerSecond, &TelemetrySnapshot::airspeedMetersPerSecond,
       &TelemetrySnapshot::xVelocityMetersPerSecond, &TelemetrySnapshot::yVelocityMetersPerSecond,
       &TelemetrySnapshot::zVelocityMetersPerSecond});
}

bool parseBattery(QByteArrayView data, TelemetrySnapshot& snapshot) {
  return parseDoubleMessage<2>(
      data, snapshot, {&TelemetrySnapshot::voltageVolts, &TelemetrySnapshot::remainingPercent});
}

bool parseAttitude(QByteArrayView data, TelemetrySnapshot& snapshot) {
  return parseDoubleMessage<3>(
      data, snapshot,
      {&TelemetrySnapshot::rollDeg, &TelemetrySnapshot::pitchDeg, &TelemetrySnapshot::yawDeg});
}

// GPS counters arrive either as varints or as length-delimited bytes.
bool readCounter(Field& field, std::optional<int>& target) {
  if (field.wireType != 2) {
    return field.readInt(target);
  }

  QByteArrayView bytes;
  if (!field.expectLengthDelimited(bytes)) {
    return false;
  }
  if (const auto parsedValue = parseCounterBytes(bytes); parsedValue.has_value()) {
    target = *parsedValue;
  }
  return true;
}

bool parseGpsInfo(QByteArrayView data, TelemetrySnapshot& snapshot) {
  return forEachField(data, [&snapshot](Field& field) {
    switch (field.number) {
    case 1:
      return readCounter(field, snapshot.gpsFixType);
    case 2:
      return readCounter(field, snapshot.satellites);
    case 3:
      return field.readDouble(snapshot.hdop);
    case 4:
      return field.readDouble(snapshot.vdop);
    default:
      return field.skip();
    }
  });
}

bool parseHomePosition(QByteArrayView data, TelemetrySnapshot& snapshot) {
  return forEachField(data, [&snapshot](Field& field) {
    switch (field.number) {
    case 1:
      return field.readDouble(snapshot.homeLatitudeDeg);
    case 2:
      return field.readDouble(snapshot.homeLongitudeDeg);
    case 3:
      return field.readDouble(snapshot.homeAltitudeMeters);
    case 4: {
      std::uint64_t value = 0;
      if (!field.expectVarint(value)) {
        return false;
      }
      snapshot.homeValid = value != 0;
      return true;
    }
    default:
      return field.skip();
    }
  });
}

bool parseStatusMessage(QByteArrayView data, TelemetrySnapshot& snapshot) {
  return forEachField(data, [&snapshot](Field& field) {
    switch (field.number) {
    case 1:
      return field.readInt(snapshot.statusSeverity);
    case 2:
      return field.readString(snapshot.statusMessage);
    default:
      return field.skip();
    }
  });
}

bool parseLinkStatus(QByteArrayView data, TelemetrySnapshot& snapshot) {
  return forEachField(data, [&snapshot](Field& field) {
    switch (field.number) {
    case 1:
      return field.readBool(snapshot.linkConnected);
    case 2:
      return field.readInt(snapshot.linkRssi);
    case 3:
      return field.readInt(snapshot.linkLatencyMs);
    default:
      return field.skip();
    }
  });
}

using MessageParser = bool (*)(QByteArrayView, TelemetrySnapshot&);

// Telemetry fields 1..8, in field-number order.
constexpr std::array<MessageParser, 8> kTelemetryMessageParsers = {
    parsePosition, parseSpeed,        parseBattery,       parseGpsInfo,
    parseAttitude, parseHomePosition, parseStatusMessage, parseLinkStatus};

bool parseTelemetry(QByteArrayView data, TelemetrySnapshot& snapshot) {
  return forEachField(data, [&snapshot](Field& field) {
    if (field.number >= 1 &&
        static_cast<std::size_t>(field.number) <= kTelemetryMessageParsers.size()) {
      QByteArrayView messageBytes;
      return field.expectLengthDelimited(messageBytes) &&
             kTelemetryMessageParsers[static_cast<std::size_t>(field.number) - 1](messageBytes,
                                                                                  snapshot);
    }

    switch (field.number) {
    case 9: {
      QByteArrayView stringBytes;
      if (!field.expectLengthDelimited(stringBytes)) {
        return false;
      }
      snapshot.flightMode = QByteArray(stringBytes.data(), stringBytes.size()).toStdString();
      return true;
    }
    case 10: {
      std::uint64_t value = 0;
      if (!field.expectVarint(value)) {
        return false;
      }
      snapshot.armed = value != 0;
      return true;
    }
    case 11: {
      std::uint64_t value = 0;
      if (!field.expectVarint(value)) {
        return false;
      }
      snapshot.timestampMs = value;
      return true;
    }
    default:
      return field.skip();
    }
  });
}

} // namespace

std::optional<DecodedTelemetryStreamResponse>
decodeTelemetryStreamResponse(const QByteArray& payload) {
  DecodedTelemetryStreamResponse response;
  bool sawKnownField = false;
  const bool parsed = forEachField(QByteArrayView(payload), [&](Field& field) {
    switch (field.number) {
    case 1: {
      std::uint64_t value = 0;
      if (!field.expectVarint(value)) {
        return false;
      }
      response.success = value != 0;
      sawKnownField = true;
      return true;
    }
    case 2: {
      QByteArrayView telemetryBytes;
      if (!field.expectLengthDelimited(telemetryBytes)) {
        return false;
      }

      TelemetrySnapshot snapshot;
      snapshot.receivedAt = std::chrono::steady_clock::now();
      if (!parseTelemetry(telemetryBytes, snapshot)) {
        return false;
      }
      response.telemetry = snapshot;
      sawKnownField = true;
      return true;
    }
    case 3: {
      std::uint64_t value = 0;
      if (!field.expectVarint(value)) {
        return false;
      }
      const std::int32_t protobufResultCode = static_cast<std::int32_t>(value);
      const std::int64_t signedValue = static_cast<std::int64_t>(protobufResultCode);
      int resultCode = 0;
      if (!checkedIntCast(signedValue, resultCode)) {
        return false;
      }
      response.resultCode = resultCode;
      sawKnownField = true;
      return true;
    }
    default:
      return field.skip();
    }
  });

  if (!parsed || !sawKnownField) {
    return std::nullopt;
  }

  return response;
}

} // namespace e2c::infrastructure::vehicle
