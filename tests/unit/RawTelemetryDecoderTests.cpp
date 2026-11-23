#include "infrastructure/vehicle/RawTelemetryDecoder.h"

#include <QtCore/QByteArray>
#include <QtTest/QtTest>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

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

QTEST_MAIN(RawTelemetryDecoderTests)
#include "RawTelemetryDecoderTests.moc"
