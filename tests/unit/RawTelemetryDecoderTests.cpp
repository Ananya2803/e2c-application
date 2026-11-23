#include "infrastructure/vehicle/RawTelemetryDecoder.h"

#include <QtCore/QByteArray>
#include <QtTest/QtTest>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>

namespace {

void appendVarint(QByteArray& bytes, std::uint64_t value) {
  do {
    std::uint8_t byte = static_cast<std::uint8_t>(value & 0x7fU);
    value >>= 7U;
    if (value != 0) {
      byte |= 0x80U;
    }
    bytes.append(static_cast<char>(byte));
  } while (value != 0);
}

void appendKey(QByteArray& bytes, int fieldNumber, int wireType) {
  appendVarint(bytes, (static_cast<std::uint64_t>(fieldNumber) << 3U) |
                          static_cast<std::uint64_t>(wireType));
}

void appendVarintField(QByteArray& bytes, int fieldNumber, std::uint64_t value) {
  appendKey(bytes, fieldNumber, 0);
  appendVarint(bytes, value);
}

void appendSignedInt32Field(QByteArray& bytes, int fieldNumber, std::int32_t value) {
  const auto signExtendedValue = static_cast<std::uint64_t>(static_cast<std::int64_t>(value));
  appendVarintField(bytes, fieldNumber, signExtendedValue);
}

void appendFloatField(QByteArray& bytes, int fieldNumber, float value) {
  appendKey(bytes, fieldNumber, 5);
  std::uint32_t raw = 0;
  std::memcpy(&raw, &value, sizeof(raw));
  bytes.append(static_cast<char>(raw & 0xffU));
  bytes.append(static_cast<char>((raw >> 8U) & 0xffU));
  bytes.append(static_cast<char>((raw >> 16U) & 0xffU));
  bytes.append(static_cast<char>((raw >> 24U) & 0xffU));
}

void appendDoubleField(QByteArray& bytes, int fieldNumber, double value) {
  appendKey(bytes, fieldNumber, 1);
  std::uint64_t raw = 0;
  std::memcpy(&raw, &value, sizeof(raw));
  bytes.append(static_cast<char>(raw & 0xffU));
  bytes.append(static_cast<char>((raw >> 8U) & 0xffU));
  bytes.append(static_cast<char>((raw >> 16U) & 0xffU));
  bytes.append(static_cast<char>((raw >> 24U) & 0xffU));
  bytes.append(static_cast<char>((raw >> 32U) & 0xffU));
  bytes.append(static_cast<char>((raw >> 40U) & 0xffU));
  bytes.append(static_cast<char>((raw >> 48U) & 0xffU));
  bytes.append(static_cast<char>((raw >> 56U) & 0xffU));
}

void appendBytesField(QByteArray& bytes, int fieldNumber, const QByteArray& value) {
  appendKey(bytes, fieldNumber, 2);
  appendVarint(bytes, static_cast<std::uint64_t>(value.size()));
  bytes.append(value);
}

void appendStringField(QByteArray& bytes, int fieldNumber, const char* value) {
  appendBytesField(bytes, fieldNumber, QByteArray(value));
}

void appendMessageField(QByteArray& bytes, int fieldNumber, const QByteArray& nested) {
  appendBytesField(bytes, fieldNumber, nested);
}

QByteArray responseWithTelemetry(const QByteArray& telemetry) {
  QByteArray response;
  appendVarintField(response, 1, 1);
  appendMessageField(response, 2, telemetry);
  return response;
}

QByteArray responseWithNestedMessage(int telemetryFieldNumber, const QByteArray& nested) {
  QByteArray telemetry;
  appendMessageField(telemetry, telemetryFieldNumber, nested);
  return responseWithTelemetry(telemetry);
}

std::optional<e2c::application::vehicle::TelemetrySnapshot>
decodeNestedMessage(int telemetryFieldNumber, const QByteArray& nested) {
  const auto decoded = e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(
      responseWithNestedMessage(telemetryFieldNumber, nested));
  if (!decoded.has_value() || !decoded->telemetry.has_value()) {
    return std::nullopt;
  }
  return decoded->telemetry;
}

bool decodesNestedMessage(int telemetryFieldNumber, const QByteArray& nested) {
  return decodeNestedMessage(telemetryFieldNumber, nested).has_value();
}

} // namespace

class RawTelemetryDecoderTests : public QObject {
  Q_OBJECT

private slots:
  void decodeTelemetryStreamResponseParsesShiftedTelemetryFields();
  void decodeTelemetryStreamResponseSkipsUnknownFieldsAcrossNestedMessages();
  void decodeTelemetryStreamResponseHandlesEmptyOrTruncatedPayload();
  void decodeTelemetryStreamResponseHandlesMalformedVarint();
  void decodeTelemetryStreamResponseHandlesInvalidWireType();
  void decodeTelemetryStreamResponseParsesSignedResultCodeValues();
  void decodeTelemetryStreamResponseRejectsInvalidFieldNumber();
  void decodeTelemetryStreamResponseRejectsBareEndGroup();
  void decodeTelemetryStreamResponseRejectsUnknownOnlyPayload();
  void decodeTelemetryStreamResponseIgnoresLengthDelimitedGpsCounters();
  void nestedMessagesSkipKnownFieldsWithMismatchedWireType();
  void nestedMessagesSkipUnknownFieldsOfEveryWireType();
  void nestedMessagesAcceptEmptyPayloadAndKeepLastRepeatedValue();
  void nestedMessagesRejectMalformedInput_data();
  void nestedMessagesRejectMalformedInput();
  void telemetryFieldsRejectMismatchedWireType_data();
  void telemetryFieldsRejectMismatchedWireType();
  void telemetrySkipsUnknownTopLevelFields();
  void responseFieldsRejectMismatchedWireType_data();
  void responseFieldsRejectMismatchedWireType();
};

void RawTelemetryDecoderTests::decodeTelemetryStreamResponseParsesShiftedTelemetryFields() {
  QByteArray position;
  appendDoubleField(position, 1, -35.363262);
  appendDoubleField(position, 2, 149.165237);
  appendDoubleField(position, 3, 584.07);
  appendFloatField(position, 4, -0.01f);
  appendFloatField(position, 5, 354.0f);

  QByteArray speed;
  appendFloatField(speed, 1, 0.02f);
  appendFloatField(speed, 2, 0.02f);
  appendFloatField(speed, 3, -0.01f);
  appendFloatField(speed, 4, 0.01f);
  appendFloatField(speed, 5, 0.00f);

  QByteArray battery;
  appendFloatField(battery, 1, 12.60f);
  appendFloatField(battery, 2, 100.0f);

  QByteArray gpsInfo;
  appendVarintField(gpsInfo, 1, 6);
  appendVarintField(gpsInfo, 2, 10);
  appendFloatField(gpsInfo, 3, 1.21f);
  appendFloatField(gpsInfo, 4, 2.00f);

  QByteArray attitude;
  appendFloatField(attitude, 1, 0.07f);
  appendFloatField(attitude, 2, 0.06f);
  appendFloatField(attitude, 3, -6.01f);

  QByteArray homePosition;
  appendDoubleField(homePosition, 1, -35.363262);
  appendDoubleField(homePosition, 2, 149.165237);
  appendFloatField(homePosition, 3, 584.09f);
  appendVarintField(homePosition, 4, 1);

  QByteArray statusMessage;
  appendVarintField(statusMessage, 1, 0);
  appendStringField(statusMessage, 2, "");

  QByteArray linkStatus;
  appendVarintField(linkStatus, 1, 1);
  appendVarintField(linkStatus, 2, 255);
  appendVarintField(linkStatus, 3, 0);

  QByteArray telemetry;
  appendMessageField(telemetry, 1, position);
  appendMessageField(telemetry, 2, speed);
  appendMessageField(telemetry, 3, battery);
  appendMessageField(telemetry, 4, gpsInfo);
  appendMessageField(telemetry, 5, attitude);
  appendMessageField(telemetry, 6, homePosition);
  appendMessageField(telemetry, 7, statusMessage);
  appendMessageField(telemetry, 8, linkStatus);
  appendStringField(telemetry, 9, "STABILIZED");
  appendVarintField(telemetry, 10, 0);
  appendVarintField(telemetry, 11, 1775542610560ULL);

  QByteArray response;
  appendVarintField(response, 1, 1);
  appendMessageField(response, 2, telemetry);
  appendVarintField(response, 3, 0);

  const auto decoded = e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(response);
  QVERIFY(decoded.has_value());
  QVERIFY(decoded->success.has_value());
  QVERIFY(decoded->resultCode.has_value());
  QVERIFY(*decoded->success);
  QCOMPARE(*decoded->resultCode, 0);
  QVERIFY(decoded->telemetry.has_value());

  const auto& snapshot = *decoded->telemetry;
  QVERIFY(snapshot.latitudeDeg.has_value());
  QVERIFY(snapshot.longitudeDeg.has_value());
  QVERIFY(snapshot.flightMode.has_value());
  QVERIFY(snapshot.armed.has_value());
  QVERIFY(snapshot.timestampMs.has_value());
  QVERIFY(snapshot.statusSeverity.has_value());
  QVERIFY(snapshot.statusMessage.has_value());
  QVERIFY(snapshot.linkConnected.has_value());
  QVERIFY(snapshot.linkRssi.has_value());
  QVERIFY(snapshot.linkLatencyMs.has_value());

  QVERIFY(std::abs(*snapshot.latitudeDeg - (-35.363262)) < 0.0001);
  QVERIFY(std::abs(*snapshot.longitudeDeg - 149.165237) < 0.0001);
  QVERIFY(std::abs(*snapshot.absoluteAltitudeMeters - 584.07) < 0.01);
  QVERIFY(std::abs(*snapshot.relativeAltitudeMeters - (-0.01)) < 0.01);
  QVERIFY(std::abs(*snapshot.headingDeg - 354.0) < 0.01);
  QVERIFY(std::abs(*snapshot.voltageVolts - 12.60) < 0.01);
  QCOMPARE(*snapshot.gpsFixType, 6);
  QCOMPARE(*snapshot.satellites, 10);
  QCOMPARE(*snapshot.statusSeverity, 0);
  QCOMPARE(QString::fromStdString(*snapshot.statusMessage), QString(""));
  QCOMPARE(*snapshot.linkConnected, true);
  QCOMPARE(*snapshot.linkRssi, 255);
  QCOMPARE(*snapshot.linkLatencyMs, 0);
  QCOMPARE(QString::fromStdString(*snapshot.flightMode), QString("STABILIZED"));
  QCOMPARE(*snapshot.armed, false);
  QCOMPARE(*snapshot.timestampMs, 1775542610560ULL);
}

void RawTelemetryDecoderTests::
    decodeTelemetryStreamResponseSkipsUnknownFieldsAcrossNestedMessages() {
  QByteArray position;
  appendDoubleField(position, 1, -35.363262);
  appendBytesField(position, 99, QByteArray("ignored"));

  QByteArray speed;
  appendFloatField(speed, 1, 0.02f);
  appendBytesField(speed, 99, QByteArray("future"));

  QByteArray battery;
  appendFloatField(battery, 1, 12.60f);
  appendVarintField(battery, 77, 42);

  QByteArray gpsInfo;
  appendVarintField(gpsInfo, 1, 6);
  appendVarintField(gpsInfo, 2, 10);
  appendFloatField(gpsInfo, 3, 1.21f);
  appendFloatField(gpsInfo, 4, 2.00f);
  appendVarintField(gpsInfo, 55, 7);
  appendBytesField(gpsInfo, 56, QByteArray("skip"));

  QByteArray attitude;
  appendFloatField(attitude, 1, 0.07f);
  appendFloatField(attitude, 2, 0.06f);
  appendFloatField(attitude, 3, -6.01f);
  appendVarintField(attitude, 80, 1);

  QByteArray homePosition;
  appendDoubleField(homePosition, 1, -35.363262);
  appendDoubleField(homePosition, 2, 149.165237);
  appendFloatField(homePosition, 3, 584.09f);
  appendVarintField(homePosition, 4, 1);
  appendBytesField(homePosition, 90, QByteArray("skip-home"));

  QByteArray linkStatus;
  appendVarintField(linkStatus, 1, 1);
  appendVarintField(linkStatus, 2, 255);
  appendVarintField(linkStatus, 3, 87);
  appendBytesField(linkStatus, 91, QByteArray("skip-link"));

  QByteArray telemetry;
  appendMessageField(telemetry, 1, position);
  appendMessageField(telemetry, 2, speed);
  appendMessageField(telemetry, 3, battery);
  appendMessageField(telemetry, 4, gpsInfo);
  appendMessageField(telemetry, 5, attitude);
  appendMessageField(telemetry, 6, homePosition);
  appendMessageField(telemetry, 8, linkStatus);
  appendStringField(telemetry, 9, "STABILIZED");
  appendVarintField(telemetry, 10, 0);
  appendVarintField(telemetry, 11, 1775542610560ULL);

  QByteArray response;
  appendVarintField(response, 1, 1);
  appendMessageField(response, 2, telemetry);
  appendVarintField(response, 3, 0);

  const auto decoded = e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(response);
  QVERIFY(decoded.has_value());
  QVERIFY(decoded->telemetry.has_value());

  const auto& snapshot = *decoded->telemetry;
  QCOMPARE(*snapshot.gpsFixType, 6);
  QCOMPARE(*snapshot.satellites, 10);
  QVERIFY(std::abs(*snapshot.groundSpeedMetersPerSecond - 0.02) < 0.01);
  QVERIFY(std::abs(*snapshot.homeAltitudeMeters - 584.09) < 0.01);
  QVERIFY(snapshot.linkLatencyMs.has_value());
  QCOMPARE(*snapshot.linkLatencyMs, 87);
}

void RawTelemetryDecoderTests::decodeTelemetryStreamResponseHandlesEmptyOrTruncatedPayload() {
  QVERIFY(!e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(QByteArray()).has_value());

  QByteArray truncatedResponse;
  appendVarintField(truncatedResponse, 1, 1);
  appendKey(truncatedResponse, 2, 2);
  appendVarint(truncatedResponse, 4);
  truncatedResponse.append('\x0a');
  truncatedResponse.append('\x03');

  QVERIFY(
      !e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(truncatedResponse).has_value());
}

void RawTelemetryDecoderTests::decodeTelemetryStreamResponseHandlesMalformedVarint() {
  QByteArray malformedVarint(11, static_cast<char>(0x80));
  QVERIFY(
      !e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(malformedVarint).has_value());

  QByteArray invalidTenthByte;
  invalidTenthByte.append('\x08');
  for (int i = 0; i < 9; ++i) {
    invalidTenthByte.append(static_cast<char>(0x80));
  }
  invalidTenthByte.append('\x02');

  QVERIFY(
      !e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(invalidTenthByte).has_value());
}

void RawTelemetryDecoderTests::decodeTelemetryStreamResponseHandlesInvalidWireType() {
  QByteArray invalidWireType;
  appendKey(invalidWireType, 1, 6);
  invalidWireType.append('\x01');

  QVERIFY(
      !e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(invalidWireType).has_value());
}

void RawTelemetryDecoderTests::decodeTelemetryStreamResponseParsesSignedResultCodeValues() {
  const std::array<std::int32_t, 3> resultCodes = {-1, std::numeric_limits<std::int32_t>::min(),
                                                   std::numeric_limits<std::int32_t>::max()};

  for (const auto expectedResultCode : resultCodes) {
    QByteArray response;
    appendSignedInt32Field(response, 3, expectedResultCode);

    const auto decoded = e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(response);
    QVERIFY(decoded.has_value());
    QVERIFY(decoded->resultCode.has_value());
    QCOMPARE(*decoded->resultCode, expectedResultCode);
  }
}

void RawTelemetryDecoderTests::decodeTelemetryStreamResponseRejectsInvalidFieldNumber() {
  QByteArray invalidFieldNumber;
  appendKey(invalidFieldNumber, 0, 0);
  invalidFieldNumber.append('\x01');

  QVERIFY(
      !e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(invalidFieldNumber).has_value());
}

void RawTelemetryDecoderTests::decodeTelemetryStreamResponseRejectsBareEndGroup() {
  QByteArray bareEndGroup;
  appendKey(bareEndGroup, 1, 4);

  QVERIFY(!e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(bareEndGroup).has_value());
}

void RawTelemetryDecoderTests::decodeTelemetryStreamResponseRejectsUnknownOnlyPayload() {
  QByteArray unknownOnly;
  appendVarintField(unknownOnly, 99, 1);
  appendBytesField(unknownOnly, 100, QByteArray("future"));

  QVERIFY(!e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(unknownOnly).has_value());
}

void RawTelemetryDecoderTests::decodeTelemetryStreamResponseIgnoresLengthDelimitedGpsCounters() {
  // fix_type and num_satellites are uint32 varints. Printable-digit payloads such as "6"
  // and "10" must not be read as decimal text; the counters stay unset.
  QByteArray battery;
  appendFloatField(battery, 1, 12.60f);

  QByteArray gpsInfo;
  appendBytesField(gpsInfo, 1, QByteArray("6"));
  appendBytesField(gpsInfo, 2, QByteArray("10"));

  QByteArray telemetry;
  appendMessageField(telemetry, 3, battery);
  appendMessageField(telemetry, 4, gpsInfo);

  QByteArray response;
  appendVarintField(response, 1, 1);
  appendMessageField(response, 2, telemetry);
  appendVarintField(response, 3, 0);

  const auto decoded = e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(response);
  QVERIFY(decoded.has_value());
  QVERIFY(decoded->telemetry.has_value());
  QVERIFY(!decoded->telemetry->gpsFixType.has_value());
  QVERIFY(!decoded->telemetry->satellites.has_value());

  // The varint encoding of the same counters still decodes.
  QByteArray varintGpsInfo;
  appendVarintField(varintGpsInfo, 1, 6);
  appendVarintField(varintGpsInfo, 2, 10);

  QByteArray varintTelemetry;
  appendMessageField(varintTelemetry, 3, battery);
  appendMessageField(varintTelemetry, 4, varintGpsInfo);

  QByteArray varintResponse;
  appendVarintField(varintResponse, 1, 1);
  appendMessageField(varintResponse, 2, varintTelemetry);
  appendVarintField(varintResponse, 3, 0);

  const auto varintDecoded =
      e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(varintResponse);
  QVERIFY(varintDecoded.has_value());
  QVERIFY(varintDecoded->telemetry.has_value());
  QCOMPARE(*varintDecoded->telemetry->gpsFixType, 6);
  QCOMPARE(*varintDecoded->telemetry->satellites, 10);
}

void RawTelemetryDecoderTests::nestedMessagesSkipKnownFieldsWithMismatchedWireType() {
  // A known nested field carrying an unexpected (but well-formed) wire type is skipped,
  // left unset, and decoding continues with the following fields.
  QByteArray position;
  appendVarintField(position, 1, 7);
  appendBytesField(position, 2, QByteArray("x"));
  appendFloatField(position, 3, 10.0f);
  appendFloatField(position, 4, 2.0f);
  appendVarintField(position, 5, 3);
  auto snapshot = decodeNestedMessage(1, position);
  QVERIFY(snapshot.has_value());
  QVERIFY(!snapshot->latitudeDeg.has_value());
  QVERIFY(!snapshot->longitudeDeg.has_value());
  QCOMPARE(*snapshot->absoluteAltitudeMeters, 10.0);
  QCOMPARE(*snapshot->relativeAltitudeMeters, 2.0);
  QVERIFY(!snapshot->headingDeg.has_value());

  QByteArray speed;
  appendVarintField(speed, 1, 1);
  appendBytesField(speed, 2, QByteArray("x"));
  appendFloatField(speed, 3, 3.0f);
  appendDoubleField(speed, 4, 4.0);
  appendFloatField(speed, 5, 5.0f);
  snapshot = decodeNestedMessage(2, speed);
  QVERIFY(snapshot.has_value());
  QVERIFY(!snapshot->groundSpeedMetersPerSecond.has_value());
  QVERIFY(!snapshot->airspeedMetersPerSecond.has_value());
  QCOMPARE(*snapshot->xVelocityMetersPerSecond, 3.0);
  QCOMPARE(*snapshot->yVelocityMetersPerSecond, 4.0);
  QCOMPARE(*snapshot->zVelocityMetersPerSecond, 5.0);

  QByteArray battery;
  appendVarintField(battery, 1, 12);
  appendFloatField(battery, 2, 50.0f);
  snapshot = decodeNestedMessage(3, battery);
  QVERIFY(snapshot.has_value());
  QVERIFY(!snapshot->voltageVolts.has_value());
  QCOMPARE(*snapshot->remainingPercent, 50.0);

  QByteArray gpsInfo;
  appendFloatField(gpsInfo, 1, 3.0f);
  appendDoubleField(gpsInfo, 2, 9.0);
  appendVarintField(gpsInfo, 3, 1);
  appendFloatField(gpsInfo, 4, 2.0f);
  snapshot = decodeNestedMessage(4, gpsInfo);
  QVERIFY(snapshot.has_value());
  QVERIFY(!snapshot->gpsFixType.has_value());
  QVERIFY(!snapshot->satellites.has_value());
  QVERIFY(!snapshot->hdop.has_value());
  QCOMPARE(*snapshot->vdop, 2.0);

  QByteArray attitude;
  appendVarintField(attitude, 1, 1);
  appendFloatField(attitude, 2, 6.0f);
  appendBytesField(attitude, 3, QByteArray("x"));
  snapshot = decodeNestedMessage(5, attitude);
  QVERIFY(snapshot.has_value());
  QVERIFY(!snapshot->rollDeg.has_value());
  QCOMPARE(*snapshot->pitchDeg, 6.0);
  QVERIFY(!snapshot->yawDeg.has_value());

  QByteArray homePosition;
  appendVarintField(homePosition, 1, 1);
  appendBytesField(homePosition, 2, QByteArray("x"));
  appendFloatField(homePosition, 3, 7.0f);
  snapshot = decodeNestedMessage(6, homePosition);
  QVERIFY(snapshot.has_value());
  QVERIFY(!snapshot->homeLatitudeDeg.has_value());
  QVERIFY(!snapshot->homeLongitudeDeg.has_value());
  QCOMPARE(*snapshot->homeAltitudeMeters, 7.0);

  QByteArray statusMessage;
  appendStringField(statusMessage, 1, "x");
  appendVarintField(statusMessage, 2, 4);
  snapshot = decodeNestedMessage(7, statusMessage);
  QVERIFY(snapshot.has_value());
  QVERIFY(!snapshot->statusSeverity.has_value());
  QVERIFY(!snapshot->statusMessage.has_value());

  QByteArray linkStatus;
  appendFloatField(linkStatus, 1, 1.0f);
  appendBytesField(linkStatus, 2, QByteArray("x"));
  appendVarintField(linkStatus, 3, 12);
  snapshot = decodeNestedMessage(8, linkStatus);
  QVERIFY(snapshot.has_value());
  QVERIFY(!snapshot->linkConnected.has_value());
  QVERIFY(!snapshot->linkRssi.has_value());
  QCOMPARE(*snapshot->linkLatencyMs, 12);
}

void RawTelemetryDecoderTests::nestedMessagesSkipUnknownFieldsOfEveryWireType() {
  QByteArray unknownFields;
  appendVarintField(unknownFields, 20, 1);
  appendDoubleField(unknownFields, 21, 1.0);
  appendBytesField(unknownFields, 22, QByteArray("future"));
  appendKey(unknownFields, 23, 3);
  appendVarintField(unknownFields, 1, 5);
  appendKey(unknownFields, 23, 4);
  appendFloatField(unknownFields, 24, 1.0f);

  for (int telemetryFieldNumber = 1; telemetryFieldNumber <= 8; ++telemetryFieldNumber) {
    const auto snapshot = decodeNestedMessage(telemetryFieldNumber, unknownFields);
    QVERIFY2(snapshot.has_value(), qPrintable(QString::number(telemetryFieldNumber)));
  }

  QByteArray speed = unknownFields;
  appendFloatField(speed, 1, 1.5f);
  const auto speedSnapshot = decodeNestedMessage(2, speed);
  QVERIFY(speedSnapshot.has_value());
  QCOMPARE(*speedSnapshot->groundSpeedMetersPerSecond, 1.5);
  QVERIFY(!speedSnapshot->airspeedMetersPerSecond.has_value());

  QByteArray battery = unknownFields;
  appendFloatField(battery, 3, 99.0f);
  appendFloatField(battery, 2, 42.0f);
  const auto batterySnapshot = decodeNestedMessage(3, battery);
  QVERIFY(batterySnapshot.has_value());
  QVERIFY(!batterySnapshot->voltageVolts.has_value());
  QCOMPARE(*batterySnapshot->remainingPercent, 42.0);

  QByteArray attitude = unknownFields;
  appendFloatField(attitude, 4, 99.0f);
  appendFloatField(attitude, 3, 1.0f);
  const auto attitudeSnapshot = decodeNestedMessage(5, attitude);
  QVERIFY(attitudeSnapshot.has_value());
  QCOMPARE(*attitudeSnapshot->yawDeg, 1.0);

  QByteArray homePosition = unknownFields;
  appendFloatField(homePosition, 5, 99.0f);
  appendVarintField(homePosition, 4, 0);
  const auto homeSnapshot = decodeNestedMessage(6, homePosition);
  QVERIFY(homeSnapshot.has_value());
  QCOMPARE(*homeSnapshot->homeValid, false);

  QByteArray statusMessage = unknownFields;
  appendVarintField(statusMessage, 3, 9);
  appendStringField(statusMessage, 2, "ok");
  const auto statusSnapshot = decodeNestedMessage(7, statusMessage);
  QVERIFY(statusSnapshot.has_value());
  QVERIFY(!statusSnapshot->statusSeverity.has_value());
  QCOMPARE(QString::fromStdString(*statusSnapshot->statusMessage), QString("ok"));

  QByteArray linkStatus = unknownFields;
  appendVarintField(linkStatus, 4, 9);
  appendVarintField(linkStatus, 1, 0);
  const auto linkSnapshot = decodeNestedMessage(8, linkStatus);
  QVERIFY(linkSnapshot.has_value());
  QCOMPARE(*linkSnapshot->linkConnected, false);
  QVERIFY(!linkSnapshot->linkRssi.has_value());
}

void RawTelemetryDecoderTests::nestedMessagesAcceptEmptyPayloadAndKeepLastRepeatedValue() {
  for (int telemetryFieldNumber = 1; telemetryFieldNumber <= 8; ++telemetryFieldNumber) {
    QVERIFY2(decodesNestedMessage(telemetryFieldNumber, QByteArray()),
             qPrintable(QString::number(telemetryFieldNumber)));
  }

  QByteArray position;
  appendDoubleField(position, 1, 1.0);
  appendFloatField(position, 1, 2.0f);
  QByteArray linkStatus;
  appendVarintField(linkStatus, 2, 10);
  appendVarintField(linkStatus, 2, 20);
  appendVarintField(linkStatus, 1, 5);

  QByteArray telemetry;
  appendMessageField(telemetry, 1, position);
  appendMessageField(telemetry, 8, linkStatus);
  appendStringField(telemetry, 9, "A");
  appendStringField(telemetry, 9, "B");
  QByteArray secondPosition;
  appendDoubleField(secondPosition, 2, 3.0);
  appendMessageField(telemetry, 1, secondPosition);

  const auto decoded =
      e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(responseWithTelemetry(telemetry));
  QVERIFY(decoded.has_value());
  QVERIFY(decoded->telemetry.has_value());
  const auto& snapshot = *decoded->telemetry;
  QCOMPARE(*snapshot.latitudeDeg, 2.0);
  QCOMPARE(*snapshot.longitudeDeg, 3.0);
  QCOMPARE(*snapshot.linkRssi, 20);
  QCOMPARE(*snapshot.linkConnected, true);
  QCOMPARE(QString::fromStdString(*snapshot.flightMode), QString("B"));
}

void RawTelemetryDecoderTests::nestedMessagesRejectMalformedInput_data() {
  QTest::addColumn<int>("telemetryFieldNumber");
  QTest::addColumn<QByteArray>("nested");

  const QByteArray unterminatedVarint(1, static_cast<char>(0x80));
  const int knownFloatField[] = {1, 1, 1, 3, 1, 1};
  for (int telemetryFieldNumber = 1; telemetryFieldNumber <= 8; ++telemetryFieldNumber) {

    QTest::addRow("%d-truncated-key", telemetryFieldNumber)
        << telemetryFieldNumber << unterminatedVarint;

    QByteArray zeroFieldNumber;
    appendKey(zeroFieldNumber, 0, 0);
    zeroFieldNumber.append('\x01');
    QTest::addRow("%d-field-zero", telemetryFieldNumber) << telemetryFieldNumber << zeroFieldNumber;

    QByteArray invalidWireType;
    appendKey(invalidWireType, 30, 6);
    invalidWireType.append('\x01');
    QTest::addRow("%d-unknown-wire-type-6", telemetryFieldNumber)
        << telemetryFieldNumber << invalidWireType;

    QByteArray knownInvalidWireType;
    appendKey(knownInvalidWireType, 1, 7);
    knownInvalidWireType.append('\x01');
    QTest::addRow("%d-known-wire-type-7", telemetryFieldNumber)
        << telemetryFieldNumber << knownInvalidWireType;

    QByteArray bareEndGroup;
    appendKey(bareEndGroup, 30, 4);
    QTest::addRow("%d-bare-end-group", telemetryFieldNumber)
        << telemetryFieldNumber << bareEndGroup;

    QByteArray knownEndGroup;
    appendKey(knownEndGroup, 2, 4);
    QTest::addRow("%d-known-end-group", telemetryFieldNumber)
        << telemetryFieldNumber << knownEndGroup;

    QByteArray unterminatedGroup;
    appendKey(unterminatedGroup, 30, 3);
    appendVarintField(unterminatedGroup, 1, 1);
    QTest::addRow("%d-unterminated-group", telemetryFieldNumber)
        << telemetryFieldNumber << unterminatedGroup;

    QByteArray mismatchedGroupEnd;
    appendKey(mismatchedGroupEnd, 30, 3);
    appendKey(mismatchedGroupEnd, 31, 4);
    QTest::addRow("%d-mismatched-group-end", telemetryFieldNumber)
        << telemetryFieldNumber << mismatchedGroupEnd;

    QByteArray lengthOverrun;
    appendKey(lengthOverrun, 30, 2);
    appendVarint(lengthOverrun, 5);
    lengthOverrun.append("abc");
    QTest::addRow("%d-unknown-length-overrun", telemetryFieldNumber)
        << telemetryFieldNumber << lengthOverrun;

    QByteArray knownLengthOverrun;
    appendKey(knownLengthOverrun, 2, 2);
    appendVarint(knownLengthOverrun, 5);
    knownLengthOverrun.append("abc");
    QTest::addRow("%d-known-length-overrun", telemetryFieldNumber)
        << telemetryFieldNumber << knownLengthOverrun;

    QByteArray truncatedUnknownFixed64;
    appendKey(truncatedUnknownFixed64, 30, 1);
    truncatedUnknownFixed64.append("1234567");
    QTest::addRow("%d-unknown-fixed64-truncated", telemetryFieldNumber)
        << telemetryFieldNumber << truncatedUnknownFixed64;

    QByteArray truncatedUnknownFixed32;
    appendKey(truncatedUnknownFixed32, 30, 5);
    truncatedUnknownFixed32.append("123");
    QTest::addRow("%d-unknown-fixed32-truncated", telemetryFieldNumber)
        << telemetryFieldNumber << truncatedUnknownFixed32;

    QByteArray truncatedUnknownVarint;
    appendKey(truncatedUnknownVarint, 30, 0);
    truncatedUnknownVarint.append(static_cast<char>(0x80));
    QTest::addRow("%d-unknown-varint-truncated", telemetryFieldNumber)
        << telemetryFieldNumber << truncatedUnknownVarint;

    QByteArray truncatedKnownVarint;
    appendKey(truncatedKnownVarint, 1, 0);
    truncatedKnownVarint.append(static_cast<char>(0x80));
    QTest::addRow("%d-known-varint-truncated", telemetryFieldNumber)
        << telemetryFieldNumber << truncatedKnownVarint;

    QByteArray trailingGarbage;
    appendVarintField(trailingGarbage, 30, 1);
    trailingGarbage.append(static_cast<char>(0xff));
    QTest::addRow("%d-trailing-garbage", telemetryFieldNumber)
        << telemetryFieldNumber << trailingGarbage;

    if (telemetryFieldNumber <= 6) {
      const int floatField = knownFloatField[telemetryFieldNumber - 1];
      QByteArray truncatedFloat;
      appendKey(truncatedFloat, floatField, 5);
      truncatedFloat.append("123");
      QTest::addRow("%d-known-fixed32-truncated", telemetryFieldNumber)
          << telemetryFieldNumber << truncatedFloat;

      QByteArray truncatedDouble;
      appendKey(truncatedDouble, floatField, 1);
      truncatedDouble.append("1234567");
      QTest::addRow("%d-known-fixed64-truncated", telemetryFieldNumber)
          << telemetryFieldNumber << truncatedDouble;
    }
  }

  const auto tooLargeForInt = static_cast<std::uint64_t>(std::numeric_limits<int>::max()) + 1U;
  QByteArray gpsFixOverflow;
  appendVarintField(gpsFixOverflow, 1, tooLargeForInt);
  QTest::newRow("gps-fix-type-overflow") << 4 << gpsFixOverflow;
  QByteArray gpsSatellitesOverflow;
  appendVarintField(gpsSatellitesOverflow, 2, tooLargeForInt);
  QTest::newRow("gps-satellites-overflow") << 4 << gpsSatellitesOverflow;
  QByteArray statusSeverityOverflow;
  appendVarintField(statusSeverityOverflow, 1, tooLargeForInt);
  QTest::newRow("status-severity-overflow") << 7 << statusSeverityOverflow;
  QByteArray linkRssiOverflow;
  appendVarintField(linkRssiOverflow, 2, tooLargeForInt);
  QTest::newRow("link-rssi-overflow") << 8 << linkRssiOverflow;
  QByteArray linkLatencyOverflow;
  appendVarintField(linkLatencyOverflow, 3, tooLargeForInt);
  QTest::newRow("link-latency-overflow") << 8 << linkLatencyOverflow;

  QByteArray homeValidAsFloat;
  appendFloatField(homeValidAsFloat, 4, 1.0f);
  QTest::newRow("home-valid-wrong-wire-type") << 6 << homeValidAsFloat;
  QByteArray homeValidAsBytes;
  appendStringField(homeValidAsBytes, 4, "1");
  QTest::newRow("home-valid-bytes") << 6 << homeValidAsBytes;

  QByteArray gpsBytesOverrun;
  appendKey(gpsBytesOverrun, 1, 2);
  appendVarint(gpsBytesOverrun, 4);
  gpsBytesOverrun.append("6");
  QTest::newRow("gps-fix-type-bytes-overrun") << 4 << gpsBytesOverrun;
}

void RawTelemetryDecoderTests::nestedMessagesRejectMalformedInput() {
  QFETCH(int, telemetryFieldNumber);
  QFETCH(QByteArray, nested);

  QVERIFY(!e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(
               responseWithNestedMessage(telemetryFieldNumber, nested))
               .has_value());
}

void RawTelemetryDecoderTests::telemetryFieldsRejectMismatchedWireType_data() {
  QTest::addColumn<QByteArray>("telemetry");

  for (int fieldNumber = 1; fieldNumber <= 9; ++fieldNumber) {
    QByteArray asVarint;
    appendVarintField(asVarint, fieldNumber, 1);
    QTest::addRow("%d-as-varint", fieldNumber) << asVarint;

    QByteArray asFloat;
    appendFloatField(asFloat, fieldNumber, 1.0f);
    QTest::addRow("%d-as-fixed32", fieldNumber) << asFloat;
  }

  for (int fieldNumber = 10; fieldNumber <= 11; ++fieldNumber) {
    QByteArray asBytes;
    appendStringField(asBytes, fieldNumber, "1");
    QTest::addRow("%d-as-bytes", fieldNumber) << asBytes;

    QByteArray asDouble;
    appendDoubleField(asDouble, fieldNumber, 1.0);
    QTest::addRow("%d-as-fixed64", fieldNumber) << asDouble;

    QByteArray truncated;
    appendKey(truncated, fieldNumber, 0);
    truncated.append(static_cast<char>(0x80));
    QTest::addRow("%d-truncated-varint", fieldNumber) << truncated;
  }

  QByteArray flightModeOverrun;
  appendKey(flightModeOverrun, 9, 2);
  appendVarint(flightModeOverrun, 10);
  flightModeOverrun.append("abc");
  QTest::newRow("9-length-overrun") << flightModeOverrun;

  QByteArray nestedOverrun;
  appendKey(nestedOverrun, 3, 2);
  appendVarint(nestedOverrun, 10);
  nestedOverrun.append("abc");
  QTest::newRow("3-length-overrun") << nestedOverrun;

  QByteArray unknownTruncated;
  appendKey(unknownTruncated, 40, 5);
  unknownTruncated.append("12");
  QTest::newRow("unknown-fixed32-truncated") << unknownTruncated;
}

void RawTelemetryDecoderTests::telemetryFieldsRejectMismatchedWireType() {
  QFETCH(QByteArray, telemetry);

  QVERIFY(
      !e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(responseWithTelemetry(telemetry))
           .has_value());
}

void RawTelemetryDecoderTests::telemetrySkipsUnknownTopLevelFields() {
  QByteArray telemetry;
  appendVarintField(telemetry, 12, 3);
  appendDoubleField(telemetry, 13, 1.0);
  appendStringField(telemetry, 14, "future");
  appendFloatField(telemetry, 15, 1.0f);
  appendKey(telemetry, 16, 3);
  appendKey(telemetry, 16, 4);
  appendVarintField(telemetry, 10, 1);

  const auto decoded =
      e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(responseWithTelemetry(telemetry));
  QVERIFY(decoded.has_value());
  QVERIFY(decoded->telemetry.has_value());
  QCOMPARE(*decoded->telemetry->armed, true);
  QVERIFY(!decoded->telemetry->timestampMs.has_value());
  QVERIFY(decoded->telemetry->receivedAt.has_value());
}

void RawTelemetryDecoderTests::responseFieldsRejectMismatchedWireType_data() {
  QTest::addColumn<QByteArray>("response");

  QByteArray successAsBytes;
  appendStringField(successAsBytes, 1, "1");
  QTest::newRow("success-as-bytes") << successAsBytes;

  QByteArray telemetryAsVarint;
  appendVarintField(telemetryAsVarint, 2, 1);
  QTest::newRow("telemetry-as-varint") << telemetryAsVarint;

  QByteArray resultCodeAsFloat;
  appendFloatField(resultCodeAsFloat, 3, 1.0f);
  QTest::newRow("result-code-as-fixed32") << resultCodeAsFloat;

  QByteArray validThenTruncated;
  appendVarintField(validThenTruncated, 1, 1);
  appendKey(validThenTruncated, 3, 0);
  validThenTruncated.append(static_cast<char>(0x80));
  QTest::newRow("valid-then-truncated-result-code") << validThenTruncated;

  QByteArray validThenUnknownOverrun;
  appendVarintField(validThenUnknownOverrun, 1, 1);
  appendKey(validThenUnknownOverrun, 9, 2);
  appendVarint(validThenUnknownOverrun, 3);
  QTest::newRow("valid-then-unknown-overrun") << validThenUnknownOverrun;
}

void RawTelemetryDecoderTests::responseFieldsRejectMismatchedWireType() {
  QFETCH(QByteArray, response);

  QVERIFY(!e2c::infrastructure::vehicle::decodeTelemetryStreamResponse(response).has_value());
}

QTEST_MAIN(RawTelemetryDecoderTests)
#include "RawTelemetryDecoderTests.moc"
