#include "infrastructure/vehicle/VehicleProtoConverters.h"

#include <chrono>
#include <cmath>
#include <limits>
#include <optional>

namespace e2c::infrastructure::vehicle {

namespace {

namespace drone = ::e2c::gcs::asset::uav::common;
namespace native_uav = ::e2c::nativegrpc::asset::uav::common;
namespace native_usv = ::e2c::nativegrpc::asset::usv::common;

// Fills every snapshot field the UAV and USV telemetry messages share. The two fields whose
// names differ per vehicle are read through the caller-supplied accessors.
template <typename Telemetry, typename RelativeAltitudeOf, typename AirspeedOf>
application::vehicle::TelemetrySnapshot
snapshotFromNativeTelemetryFields(const Telemetry& telemetry, RelativeAltitudeOf relativeAltitudeOf,
                                  AirspeedOf airspeedOf) {
  application::vehicle::TelemetrySnapshot snapshot;
  snapshot.receivedAt = std::chrono::steady_clock::now();

  if (telemetry.has_position()) {
    const auto& position = telemetry.position();
    snapshot.latitudeDeg = position.lat_deg();
    snapshot.longitudeDeg = position.lon_deg();
    snapshot.absoluteAltitudeMeters = position.abs_alt_m();
    snapshot.relativeAltitudeMeters = relativeAltitudeOf(position);
    snapshot.headingDeg = position.heading_deg();
  }

  if (telemetry.has_speed()) {
    const auto& speed = telemetry.speed();
    snapshot.groundSpeedMetersPerSecond = speed.ground_speed_ms();
    snapshot.airspeedMetersPerSecond = airspeedOf(speed);
    snapshot.xVelocityMetersPerSecond = speed.vx_ms();
    snapshot.yVelocityMetersPerSecond = speed.vy_ms();
    snapshot.zVelocityMetersPerSecond = speed.vz_ms();
  }

  if (telemetry.has_battery()) {
    const auto& battery = telemetry.battery();
    snapshot.voltageVolts = battery.voltage_v();
    snapshot.remainingPercent = battery.remaining_percent();
  }

  if (telemetry.has_gps_info()) {
    const auto& gpsInfo = telemetry.gps_info();
    if (gpsInfo.fix_type() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.gpsFixType = static_cast<int>(gpsInfo.fix_type());
    }
    if (gpsInfo.num_satellites() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.satellites = static_cast<int>(gpsInfo.num_satellites());
    }
    snapshot.hdop = gpsInfo.hdop();
    snapshot.vdop = gpsInfo.vdop();
  }

  if (telemetry.has_attitude()) {
    const auto& attitude = telemetry.attitude();
    snapshot.rollDeg = attitude.roll_deg();
    snapshot.pitchDeg = attitude.pitch_deg();
    snapshot.yawDeg = attitude.yaw_deg();
  }

  if (telemetry.has_home_position()) {
    const auto& homePosition = telemetry.home_position();
    snapshot.homeLatitudeDeg = homePosition.lat_deg();
    snapshot.homeLongitudeDeg = homePosition.lon_deg();
    snapshot.homeAltitudeMeters = homePosition.alt_m();
    snapshot.homeValid = homePosition.valid() != 0;
  }

  if (telemetry.has_status_message()) {
    const auto& statusMessage = telemetry.status_message();
    if (statusMessage.severity() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.statusSeverity = static_cast<int>(statusMessage.severity());
    }
    if (!statusMessage.message().empty()) {
      snapshot.statusMessage = statusMessage.message();
    }
  }

  if (telemetry.has_link_status()) {
    const auto& linkStatus = telemetry.link_status();
    snapshot.linkConnected = linkStatus.is_connected() != 0;
    if (linkStatus.rssi_value() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.linkRssi = static_cast<int>(linkStatus.rssi_value());
    }
    if (linkStatus.latency_ms() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.linkLatencyMs = static_cast<int>(linkStatus.latency_ms());
    }
  }

  if (!telemetry.asset_mode().empty()) {
    snapshot.flightMode = telemetry.asset_mode();
  }
  snapshot.armed = telemetry.armed() != 0;
  if (telemetry.timestamp_ms() != 0) {
    snapshot.timestampMs = telemetry.timestamp_ms();
  }

  return snapshot;
}

// How a non-finite param1..param4 / altitude is reported. The Qt converter has always named the
// offending field; the native converters report one generic message. Both are kept as they were.
enum class NonFiniteValueReport { PerField, Combined };

std::optional<QString> missionItemValidationError(const domain::mission::MissionItem& missionItem,
                                                  std::uint16_t expectedSequence,
                                                  NonFiniteValueReport nonFiniteValueReport) {
  if (missionItem.sequence != expectedSequence) {
    return QString("sequence mismatch; expected %1 but received %2")
        .arg(static_cast<qulonglong>(expectedSequence))
        .arg(static_cast<qulonglong>(missionItem.sequence));
  }

  if (missionItem.latitudeDegE7 < -900000000 || missionItem.latitudeDegE7 > 900000000) {
    return QString("invalid latitude %1 degE7").arg(missionItem.latitudeDegE7);
  }

  if (missionItem.longitudeDegE7 < -1800000000 || missionItem.longitudeDegE7 > 1800000000) {
    return QString("invalid longitude %1 degE7").arg(missionItem.longitudeDegE7);
  }

  if (nonFiniteValueReport == NonFiniteValueReport::Combined) {
    if (!std::isfinite(missionItem.param1) || !std::isfinite(missionItem.param2) ||
        !std::isfinite(missionItem.param3) || !std::isfinite(missionItem.param4) ||
        !std::isfinite(missionItem.altitudeMeters)) {
      return QString("mission item contains a non-finite value");
    }
    return std::nullopt;
  }

  if (!std::isfinite(missionItem.param1)) {
    return QString("non-finite param1");
  }

  if (!std::isfinite(missionItem.param2)) {
    return QString("non-finite param2");
  }

  if (!std::isfinite(missionItem.param3)) {
    return QString("non-finite param3");
  }

  if (!std::isfinite(missionItem.param4)) {
    return QString("non-finite param4");
  }

  if (!std::isfinite(missionItem.altitudeMeters)) {
    return QString("invalid altitude");
  }

  return std::nullopt;
}

// The native UAV and USV MissionItem messages share one schema, so one conversion serves both.
template <typename NativeMissionItem>
std::variant<NativeMissionItem, QString>
toNativeMissionItem(const domain::mission::MissionItem& missionItem,
                    std::uint16_t expectedSequence) {
  if (auto error = missionItemValidationError(missionItem, expectedSequence,
                                              NonFiniteValueReport::Combined)) {
    return *error;
  }

  NativeMissionItem rpcMissionItem;
  rpcMissionItem.set_seq(static_cast<std::uint32_t>(missionItem.sequence));
  rpcMissionItem.set_frame(missionItem.frame);
  rpcMissionItem.set_command(missionItem.command);
  rpcMissionItem.set_current(expectedSequence == 0 ? 1U : 0U);
  rpcMissionItem.set_autocontinue(missionItem.autoContinue ? 1U : 0U);
  rpcMissionItem.set_param1(missionItem.param1);
  rpcMissionItem.set_param2(missionItem.param2);
  rpcMissionItem.set_param3(missionItem.param3);
  rpcMissionItem.set_param4(missionItem.param4);
  rpcMissionItem.set_x(missionItem.latitudeDegE7);
  rpcMissionItem.set_y(missionItem.longitudeDegE7);
  rpcMissionItem.set_z(missionItem.altitudeMeters);
  rpcMissionItem.set_mission_type(missionItem.missionType);
  return rpcMissionItem;
}

} // namespace

application::vehicle::CommandResult commandResultFromResponse(const QString& actionName,
                                                              bool accepted, int resultCode,
                                                              QString message) {
  if (message.isEmpty()) {
    message =
        accepted
            ? QString("%1 command accepted.").arg(actionName)
            : QString("%1 command was rejected (result code %2).").arg(actionName).arg(resultCode);
  } else if (!accepted && resultCode != 0 &&
             !message.contains(QStringLiteral("result code"), Qt::CaseInsensitive)) {
    message = QString("%1 (result code %2)").arg(message).arg(resultCode);
  }

  return {accepted, message.toStdString()};
}

application::vehicle::TelemetrySnapshot
snapshotFromNativeTelemetry(const native_uav::Telemetry& telemetry) {
  return snapshotFromNativeTelemetryFields(
      telemetry, [](const native_uav::Position& position) { return position.rel_alt_m(); },
      [](const native_uav::Speed& speed) { return speed.airspeed_ms(); });
}

application::vehicle::TelemetrySnapshot
snapshotFromNativeTelemetry(const native_usv::Telemetry& telemetry) {
  // The USV reports depth and speed through water where the UAV reports relative altitude and
  // airspeed; they surface through the same snapshot fields.
  return snapshotFromNativeTelemetryFields(
      telemetry, [](const native_usv::Position& position) { return position.depth_m(); },
      [](const native_usv::Speed& speed) { return speed.water_speed_ms(); });
}

MissionItemConversionResult toRpcMissionItem(const domain::mission::MissionItem& missionItem,
                                             std::uint16_t expectedSequence) {
  if (auto error = missionItemValidationError(missionItem, expectedSequence,
                                              NonFiniteValueReport::PerField)) {
    return *error;
  }

  drone::MissionItem rpcMissionItem;
  rpcMissionItem.setSeq(static_cast<std::uint32_t>(missionItem.sequence));
  rpcMissionItem.setFrame(missionItem.frame);
  rpcMissionItem.setCommand(missionItem.command);
  rpcMissionItem.setCurrent(expectedSequence == 0 ? 1U : 0U);
  rpcMissionItem.setAutocontinue(missionItem.autoContinue ? 1U : 0U);
  rpcMissionItem.setParam1(missionItem.param1);
  rpcMissionItem.setParam2(missionItem.param2);
  rpcMissionItem.setParam3(missionItem.param3);
  rpcMissionItem.setParam4(missionItem.param4);
  rpcMissionItem.setX(missionItem.latitudeDegE7);
  rpcMissionItem.setY(missionItem.longitudeDegE7);
  rpcMissionItem.setZ(missionItem.altitudeMeters);
  rpcMissionItem.setMissionType(missionItem.missionType);
  return rpcMissionItem;
}

NativeUavMissionItemConversionResult
toNativeUavRpcMissionItem(const domain::mission::MissionItem& missionItem,
                          std::uint16_t expectedSequence) {
  return toNativeMissionItem<native_uav::MissionItem>(missionItem, expectedSequence);
}

NativeUsvMissionItemConversionResult
toNativeUsvRpcMissionItem(const domain::mission::MissionItem& missionItem,
                          std::uint16_t expectedSequence) {
  return toNativeMissionItem<native_usv::MissionItem>(missionItem, expectedSequence);
}

} // namespace e2c::infrastructure::vehicle
