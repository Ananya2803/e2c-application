#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "domain/mission/MissionItem.h"
#include "e2c/gcs/asset/uav/common/command.qpb.h"
#include "command.pb.h"
#include "usv/command.pb.h"

#include <QtCore/QString>

#include <cstdint>
#include <variant>

// Conversions between the domain/application vehicle types and the generated gRPC messages of
// the Qt (UAV) and native (UAV + USV) stacks. They live outside QGrpcVehicleCommandApi.cpp so the
// field mapping, validation and result wording can be pinned by unit tests.
namespace e2c::infrastructure::vehicle {

using MissionItemConversionResult =
    std::variant<::e2c::gcs::asset::uav::common::MissionItem, QString>;
using NativeUavMissionItemConversionResult =
    std::variant<::e2c::nativegrpc::asset::uav::common::MissionItem, QString>;
using NativeUsvMissionItemConversionResult =
    std::variant<::e2c::nativegrpc::asset::usv::common::MissionItem, QString>;

// Builds the result of a completed command RPC from the response fields shared by every backend.
// `success` is the authoritative acceptance flag; `resultCode` only adds detail to the message.
application::vehicle::CommandResult commandResultFromResponse(const QString& actionName,
                                                              bool accepted, int resultCode,
                                                              QString message);

// The UAV and USV telemetry messages are identical except for two fields: the UAV reports
// rel_alt_m / airspeed_ms, the USV reports depth_m / water_speed_ms in the same slots.
application::vehicle::TelemetrySnapshot
snapshotFromNativeTelemetry(const ::e2c::nativegrpc::asset::uav::common::Telemetry& telemetry);
application::vehicle::TelemetrySnapshot
snapshotFromNativeTelemetry(const ::e2c::nativegrpc::asset::usv::common::Telemetry& telemetry);

// Validates one mission item and converts it for the given backend. The error text differs
// between the Qt and native converters for non-finite values (per field vs. one message).
MissionItemConversionResult toRpcMissionItem(const domain::mission::MissionItem& missionItem,
                                             std::uint16_t expectedSequence);
NativeUavMissionItemConversionResult
toNativeUavRpcMissionItem(const domain::mission::MissionItem& missionItem,
                          std::uint16_t expectedSequence);
NativeUsvMissionItemConversionResult
toNativeUsvRpcMissionItem(const domain::mission::MissionItem& missionItem,
                          std::uint16_t expectedSequence);

} // namespace e2c::infrastructure::vehicle
