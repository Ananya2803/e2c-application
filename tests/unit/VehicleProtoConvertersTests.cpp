#include "infrastructure/vehicle/VehicleProtoConverters.h"

#include <QtTest/QtTest>

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <variant>

namespace {

namespace vehicle = e2c::infrastructure::vehicle;
namespace drone = ::e2c::gcs::asset::uav::common;
namespace native_uav = ::e2c::nativegrpc::asset::uav::common;
namespace native_usv = ::e2c::nativegrpc::asset::usv::common;
using e2c::domain::mission::MissionItem;

constexpr std::uint32_t kAboveIntMax =
    static_cast<std::uint32_t>(std::numeric_limits<int>::max()) + 1U;

// Fills every field the UAV and USV telemetry messages share with distinct values.
template <typename Telemetry> void fillSharedTelemetryFields(Telemetry& telemetry) {
  auto* position = telemetry.mutable_position();
  position->set_lat_deg(47.25);
  position->set_lon_deg(8.5);
  position->set_abs_alt_m(512.75);
  position->set_heading_deg(270.5F);

  auto* speed = telemetry.mutable_speed();
  speed->set_ground_speed_ms(12.5F);
  speed->set_vx_ms(1.5F);
  speed->set_vy_ms(-2.5F);
  speed->set_vz_ms(0.25F);

  auto* battery = telemetry.mutable_battery();
  battery->set_voltage_v(15.75F);
  battery->set_remaining_percent(64.5F);

  auto* gpsInfo = telemetry.mutable_gps_info();
  gpsInfo->set_fix_type(3U);
  gpsInfo->set_num_satellites(14U);
  gpsInfo->set_hdop(0.75F);
  gpsInfo->set_vdop(1.25F);

  auto* attitude = telemetry.mutable_attitude();
  attitude->set_roll_deg(-4.5F);
  attitude->set_pitch_deg(2.25F);
  attitude->set_yaw_deg(181.5F);

  auto* homePosition = telemetry.mutable_home_position();
  homePosition->set_lat_deg(47.0);
  homePosition->set_lon_deg(8.0);
  homePosition->set_alt_m(400.5F);
  homePosition->set_valid(1U);

  auto* statusMessage = telemetry.mutable_status_message();
  statusMessage->set_severity(4U);
  statusMessage->set_message("Low battery");

  auto* linkStatus = telemetry.mutable_link_status();
  linkStatus->set_is_connected(1U);
  linkStatus->set_rssi_value(87U);
  linkStatus->set_latency_ms(42U);

  telemetry.set_asset_mode("AUTO");
  telemetry.set_armed(1U);
  telemetry.set_timestamp_ms(1'700'000'000'123ULL);
}

void verifySharedSnapshotFields(const e2c::application::vehicle::TelemetrySnapshot& snapshot) {
  QVERIFY(snapshot.receivedAt.has_value());
  QCOMPARE(snapshot.latitudeDeg, std::optional<double>(47.25));
  QCOMPARE(snapshot.longitudeDeg, std::optional<double>(8.5));
  QCOMPARE(snapshot.absoluteAltitudeMeters, std::optional<double>(512.75));
  QCOMPARE(snapshot.headingDeg, std::optional<double>(270.5));
  QCOMPARE(snapshot.groundSpeedMetersPerSecond, std::optional<double>(12.5));
  QCOMPARE(snapshot.xVelocityMetersPerSecond, std::optional<double>(1.5));
  QCOMPARE(snapshot.yVelocityMetersPerSecond, std::optional<double>(-2.5));
  QCOMPARE(snapshot.zVelocityMetersPerSecond, std::optional<double>(0.25));
  QCOMPARE(snapshot.voltageVolts, std::optional<double>(15.75));
  QCOMPARE(snapshot.remainingPercent, std::optional<double>(64.5));
  QCOMPARE(snapshot.gpsFixType, std::optional<int>(3));
  QCOMPARE(snapshot.satellites, std::optional<int>(14));
  QCOMPARE(snapshot.hdop, std::optional<double>(0.75));
  QCOMPARE(snapshot.vdop, std::optional<double>(1.25));
  QCOMPARE(snapshot.rollDeg, std::optional<double>(-4.5));
  QCOMPARE(snapshot.pitchDeg, std::optional<double>(2.25));
  QCOMPARE(snapshot.yawDeg, std::optional<double>(181.5));
  QCOMPARE(snapshot.homeLatitudeDeg, std::optional<double>(47.0));
  QCOMPARE(snapshot.homeLongitudeDeg, std::optional<double>(8.0));
  QCOMPARE(snapshot.homeAltitudeMeters, std::optional<double>(400.5));
  QCOMPARE(snapshot.homeValid, std::optional<bool>(true));
  QCOMPARE(snapshot.statusSeverity, std::optional<int>(4));
  QCOMPARE(snapshot.statusMessage, std::optional<std::string>("Low battery"));
  QCOMPARE(snapshot.linkConnected, std::optional<bool>(true));
  QCOMPARE(snapshot.linkRssi, std::optional<int>(87));
  QCOMPARE(snapshot.linkLatencyMs, std::optional<int>(42));
  QCOMPARE(snapshot.flightMode, std::optional<std::string>("AUTO"));
  QCOMPARE(snapshot.armed, std::optional<bool>(true));
  QCOMPARE(snapshot.timestampMs, std::optional<std::uint64_t>(1'700'000'000'123ULL));
}

// Absent sub-messages leave their snapshot fields unset; only `armed` is always reported.
template <typename Telemetry> void verifyEmptyTelemetrySnapshot() {
  const auto snapshot = vehicle::snapshotFromNativeTelemetry(Telemetry{});
  QVERIFY(snapshot.receivedAt.has_value());
  QVERIFY(!snapshot.latitudeDeg.has_value());
  QVERIFY(!snapshot.relativeAltitudeMeters.has_value());
  QVERIFY(!snapshot.groundSpeedMetersPerSecond.has_value());
  QVERIFY(!snapshot.airspeedMetersPerSecond.has_value());
  QVERIFY(!snapshot.voltageVolts.has_value());
  QVERIFY(!snapshot.gpsFixType.has_value());
  QVERIFY(!snapshot.rollDeg.has_value());
  QVERIFY(!snapshot.homeValid.has_value());
  QVERIFY(!snapshot.statusSeverity.has_value());
  QVERIFY(!snapshot.linkConnected.has_value());
  QVERIFY(!snapshot.flightMode.has_value());
  QVERIFY(!snapshot.timestampMs.has_value());
  QCOMPARE(snapshot.armed, std::optional<bool>(false));
}

// uint32 values that do not fit an int are dropped rather than wrapped; an empty status text
// keeps the severity but leaves the message unset.
template <typename Telemetry> void verifyOutOfRangeTelemetrySnapshot() {
  Telemetry telemetry;
  telemetry.mutable_gps_info()->set_fix_type(kAboveIntMax);
  telemetry.mutable_gps_info()->set_num_satellites(kAboveIntMax);
  telemetry.mutable_status_message()->set_severity(kAboveIntMax);
  telemetry.mutable_link_status()->set_rssi_value(kAboveIntMax);
  telemetry.mutable_link_status()->set_latency_ms(kAboveIntMax);
  telemetry.mutable_home_position()->set_valid(0U);

  auto snapshot = vehicle::snapshotFromNativeTelemetry(telemetry);
  QVERIFY(!snapshot.gpsFixType.has_value());
  QVERIFY(!snapshot.satellites.has_value());
  QCOMPARE(snapshot.hdop, std::optional<double>(0.0));
  QVERIFY(!snapshot.statusSeverity.has_value());
  QVERIFY(!snapshot.statusMessage.has_value());
  QVERIFY(!snapshot.linkRssi.has_value());
  QVERIFY(!snapshot.linkLatencyMs.has_value());
  QCOMPARE(snapshot.linkConnected, std::optional<bool>(false));
  QCOMPARE(snapshot.homeValid, std::optional<bool>(false));

  telemetry.mutable_status_message()->set_severity(2U);
  snapshot = vehicle::snapshotFromNativeTelemetry(telemetry);
  QCOMPARE(snapshot.statusSeverity, std::optional<int>(2));
  QVERIFY(!snapshot.statusMessage.has_value());
}

MissionItem sampleMissionItem(std::uint16_t sequence) {
  MissionItem item;
  item.sequence = sequence;
  item.frame = 6U;
  item.command = 21U;
  item.autoContinue = false;
  item.param1 = 1.5F;
  item.param2 = 2.5F;
  item.param3 = 3.5F;
  item.param4 = 4.5F;
  item.latitudeDegE7 = 472500000;
  item.longitudeDegE7 = -85000000;
  item.altitudeMeters = 35.25F;
  item.missionType = 2U;
  return item;
}

template <typename NativeMissionItem> void verifyNativeMissionItem(const NativeMissionItem& rpc) {
  QCOMPARE(rpc.seq(), 1U);
  QCOMPARE(rpc.frame(), 6U);
  QCOMPARE(rpc.command(), 21U);
  QCOMPARE(rpc.current(), 0U);
  QCOMPARE(rpc.autocontinue(), 0U);
  QCOMPARE(rpc.param1(), 1.5F);
  QCOMPARE(rpc.param2(), 2.5F);
  QCOMPARE(rpc.param3(), 3.5F);
  QCOMPARE(rpc.param4(), 4.5F);
  QCOMPARE(rpc.x(), 472500000);
  QCOMPARE(rpc.y(), -85000000);
  QCOMPARE(rpc.z(), 35.25F);
  QCOMPARE(rpc.mission_type(), 2U);
}

template <typename Result> QString conversionError(const Result& result) {
  if (!std::holds_alternative<QString>(result)) {
    return QStringLiteral("<converted>");
  }
  return std::get<QString>(result);
}

// Runs one invalid item through all three converters. The Qt converter names the non-finite
// field; the native ones report a single message.
void verifyMissionItemError(const MissionItem& item, std::uint16_t expectedSequence,
                            const QString& qtError, const QString& nativeError) {
  QCOMPARE(conversionError(vehicle::toRpcMissionItem(item, expectedSequence)), qtError);
  QCOMPARE(conversionError(vehicle::toNativeUavRpcMissionItem(item, expectedSequence)),
           nativeError);
  QCOMPARE(conversionError(vehicle::toNativeUsvRpcMissionItem(item, expectedSequence)),
           nativeError);
}

} // namespace

class VehicleProtoConvertersTests : public QObject {
  Q_OBJECT

private slots:
  void nativeUavTelemetryMapsEveryField() {
    native_uav::Telemetry telemetry;
    fillSharedTelemetryFields(telemetry);
    telemetry.mutable_position()->set_rel_alt_m(30.5F);
    telemetry.mutable_speed()->set_airspeed_ms(14.25F);

    const auto snapshot = vehicle::snapshotFromNativeTelemetry(telemetry);
    verifySharedSnapshotFields(snapshot);
    QCOMPARE(snapshot.relativeAltitudeMeters, std::optional<double>(30.5));
    QCOMPARE(snapshot.airspeedMetersPerSecond, std::optional<double>(14.25));
  }

  void nativeUsvTelemetryMapsDepthAndWaterSpeed() {
    native_usv::Telemetry telemetry;
    fillSharedTelemetryFields(telemetry);
    telemetry.mutable_position()->set_depth_m(1.75F);
    telemetry.mutable_speed()->set_water_speed_ms(3.5F);

    const auto snapshot = vehicle::snapshotFromNativeTelemetry(telemetry);
    verifySharedSnapshotFields(snapshot);
    QCOMPARE(snapshot.relativeAltitudeMeters, std::optional<double>(1.75));
    QCOMPARE(snapshot.airspeedMetersPerSecond, std::optional<double>(3.5));
  }

  void emptyNativeTelemetryLeavesFieldsUnset() {
    verifyEmptyTelemetrySnapshot<native_uav::Telemetry>();
    verifyEmptyTelemetrySnapshot<native_usv::Telemetry>();
  }

  void outOfRangeNativeTelemetryValuesAreDropped() {
    verifyOutOfRangeTelemetrySnapshot<native_uav::Telemetry>();
    verifyOutOfRangeTelemetrySnapshot<native_usv::Telemetry>();
  }

  void qtMissionItemMapsEveryField() {
    const auto result = vehicle::toRpcMissionItem(sampleMissionItem(1U), 1U);
    QVERIFY(std::holds_alternative<drone::MissionItem>(result));
    const auto& rpc = std::get<drone::MissionItem>(result);
    QCOMPARE(static_cast<std::uint32_t>(rpc.seq()), 1U);
    QCOMPARE(static_cast<std::uint32_t>(rpc.frame()), 6U);
    QCOMPARE(static_cast<std::uint32_t>(rpc.command()), 21U);
    QCOMPARE(static_cast<std::uint32_t>(rpc.current()), 0U);
    QCOMPARE(static_cast<std::uint32_t>(rpc.autocontinue()), 0U);
    QCOMPARE(static_cast<float>(rpc.param1()), 1.5F);
    QCOMPARE(static_cast<float>(rpc.param2()), 2.5F);
    QCOMPARE(static_cast<float>(rpc.param3()), 3.5F);
    QCOMPARE(static_cast<float>(rpc.param4()), 4.5F);
    QCOMPARE(static_cast<std::int32_t>(rpc.x()), 472500000);
    QCOMPARE(static_cast<std::int32_t>(rpc.y()), -85000000);
    QCOMPARE(static_cast<float>(rpc.z()), 35.25F);
    QCOMPARE(static_cast<std::uint32_t>(rpc.missionType()), 2U);
  }

  void nativeMissionItemsMapEveryField() {
    const auto uav = vehicle::toNativeUavRpcMissionItem(sampleMissionItem(1U), 1U);
    QVERIFY(std::holds_alternative<native_uav::MissionItem>(uav));
    verifyNativeMissionItem(std::get<native_uav::MissionItem>(uav));

    const auto usv = vehicle::toNativeUsvRpcMissionItem(sampleMissionItem(1U), 1U);
    QVERIFY(std::holds_alternative<native_usv::MissionItem>(usv));
    verifyNativeMissionItem(std::get<native_usv::MissionItem>(usv));
  }

  void firstMissionItemIsMarkedCurrentAndAutoContinueIsCopied() {
    MissionItem item = sampleMissionItem(0U);
    item.autoContinue = true;
    // `current` comes from the position in the mission, not from the domain item's flag.
    item.current = false;

    const auto qt = std::get<drone::MissionItem>(vehicle::toRpcMissionItem(item, 0U));
    QCOMPARE(static_cast<std::uint32_t>(qt.current()), 1U);
    QCOMPARE(static_cast<std::uint32_t>(qt.autocontinue()), 1U);

    const auto uav =
        std::get<native_uav::MissionItem>(vehicle::toNativeUavRpcMissionItem(item, 0U));
    QCOMPARE(uav.current(), 1U);
    QCOMPARE(uav.autocontinue(), 1U);

    const auto usv =
        std::get<native_usv::MissionItem>(vehicle::toNativeUsvRpcMissionItem(item, 0U));
    QCOMPARE(usv.current(), 1U);
    QCOMPARE(usv.autocontinue(), 1U);
  }

  void boundaryCoordinatesAreAccepted() {
    MissionItem item = sampleMissionItem(2U);
    item.latitudeDegE7 = -900000000;
    item.longitudeDegE7 = 1800000000;
    QVERIFY(std::holds_alternative<drone::MissionItem>(vehicle::toRpcMissionItem(item, 2U)));
    QVERIFY(std::holds_alternative<native_uav::MissionItem>(
        vehicle::toNativeUavRpcMissionItem(item, 2U)));
    QVERIFY(std::holds_alternative<native_usv::MissionItem>(
        vehicle::toNativeUsvRpcMissionItem(item, 2U)));
  }

  void invalidMissionItemsReportTheFirstProblem() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const QString nonFinite = QStringLiteral("mission item contains a non-finite value");

    MissionItem item = sampleMissionItem(5U);
    item.latitudeDegE7 = 900000001;
    item.param1 = nan;
    // The sequence is checked before anything else.
    verifyMissionItemError(item, 4U, QStringLiteral("sequence mismatch; expected 4 but received 5"),
                           QStringLiteral("sequence mismatch; expected 4 but received 5"));
    // Then latitude, before longitude and the parameters.
    item.longitudeDegE7 = -1800000001;
    verifyMissionItemError(item, 5U, QStringLiteral("invalid latitude 900000001 degE7"),
                           QStringLiteral("invalid latitude 900000001 degE7"));

    item.latitudeDegE7 = 0;
    verifyMissionItemError(item, 5U, QStringLiteral("invalid longitude -1800000001 degE7"),
                           QStringLiteral("invalid longitude -1800000001 degE7"));

    item.longitudeDegE7 = 0;
    item.param2 = inf;
    verifyMissionItemError(item, 5U, QStringLiteral("non-finite param1"), nonFinite);

    item.param1 = 0.0F;
    verifyMissionItemError(item, 5U, QStringLiteral("non-finite param2"), nonFinite);

    item.param2 = 0.0F;
    item.param3 = -inf;
    verifyMissionItemError(item, 5U, QStringLiteral("non-finite param3"), nonFinite);

    item.param3 = 0.0F;
    item.param4 = nan;
    verifyMissionItemError(item, 5U, QStringLiteral("non-finite param4"), nonFinite);

    item.param4 = 0.0F;
    item.altitudeMeters = inf;
    verifyMissionItemError(item, 5U, QStringLiteral("invalid altitude"), nonFinite);
  }

  void commandResultUsesSuccessAsTheAcceptanceFlag() {
    auto result = vehicle::commandResultFromResponse(QStringLiteral("Arm"), true, 0, QString());
    QVERIFY(result.accepted);
    QCOMPARE(result.message, std::string("Arm command accepted."));

    // A zero result code never turns a rejection into an acceptance.
    result = vehicle::commandResultFromResponse(QStringLiteral("Arm"), false, 0, QString());
    QVERIFY(!result.accepted);
    QCOMPARE(result.message, std::string("Arm command was rejected (result code 0)."));

    result = vehicle::commandResultFromResponse(QStringLiteral("Takeoff"), false, 4, QString());
    QVERIFY(!result.accepted);
    QCOMPARE(result.message, std::string("Takeoff command was rejected (result code 4)."));

    // An accepted response keeps a non-zero result code out of its message.
    result = vehicle::commandResultFromResponse(QStringLiteral("Land"), true, 7,
                                                QStringLiteral("Landing"));
    QVERIFY(result.accepted);
    QCOMPARE(result.message, std::string("Landing"));
  }

  void commandResultAppendsTheCodeToRejectionMessages() {
    auto result = vehicle::commandResultFromResponse(QStringLiteral("Arm"), false, 3,
                                                     QStringLiteral("Pre-arm check failed"));
    QCOMPARE(result.message, std::string("Pre-arm check failed (result code 3)"));

    // A message that already mentions the code (any case) is left alone.
    result = vehicle::commandResultFromResponse(QStringLiteral("Arm"), false, 3,
                                                QStringLiteral("Denied, Result Code 3"));
    QCOMPARE(result.message, std::string("Denied, Result Code 3"));

    // A zero code adds nothing.
    result = vehicle::commandResultFromResponse(QStringLiteral("Arm"), false, 0,
                                                QStringLiteral("Denied"));
    QVERIFY(!result.accepted);
    QCOMPARE(result.message, std::string("Denied"));
  }
};

QTEST_MAIN(VehicleProtoConvertersTests)
#include "VehicleProtoConvertersTests.moc"
