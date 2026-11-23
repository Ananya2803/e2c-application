#include "infrastructure/vehicle/VehicleCommandRequests.h"

#include <cmath>
#include <cstdint>
#include <utility>

namespace e2c::infrastructure::vehicle {

namespace {

namespace qt_uav = ::e2c::gcs::asset::uav::common;
namespace native_uav = ::e2c::nativegrpc::asset::uav::common;
namespace native_usv = ::e2c::nativegrpc::asset::usv::common;

constexpr std::uint32_t kHomePositionValid = 1U;
constexpr std::uint32_t kMissionCurrentTrue = 1U;
constexpr std::uint32_t kMissionAutoContinueTrue = 1U;
constexpr std::uint32_t kMissionFrameGlobalRelativeAlt = 3U;
constexpr std::uint32_t kMissionCommandNavWaypoint = 16U;
constexpr std::uint32_t kMissionTypeStandard = 0U;

std::int32_t toDegE7(double degrees) {
  return static_cast<std::int32_t>(std::llround(degrees * 1e7));
}

// The native UAV and USV messages are generated from identically shaped schemas, so one
// template fills either.
template <typename Request> void fillNativeForceRequest(Request& request, bool force) {
  request.set_force(force ? 1U : 0U);
}

template <typename Request>
void fillNativeSetHomeRequest(Request& request, const domain::navigation::GeoPoint& homePosition) {
  auto& mslPosition = *request.mutable_msl_position();
  mslPosition.set_lat_deg(homePosition.latitude);
  mslPosition.set_lon_deg(homePosition.longitude);
  mslPosition.set_alt_m(static_cast<float>(homePosition.altitudeMeters));
  mslPosition.set_valid(kHomePositionValid);
}

template <typename Request>
void fillNativeGotoLocationRequest(Request& request,
                                   const domain::navigation::GeoPoint& targetLocation) {
  auto& item = *request.mutable_item();
  item.set_seq(0U);
  item.set_frame(kMissionFrameGlobalRelativeAlt);
  item.set_command(kMissionCommandNavWaypoint);
  item.set_current(kMissionCurrentTrue);
  item.set_autocontinue(kMissionAutoContinueTrue);
  item.set_param1(0.0F);
  item.set_param2(0.0F);
  item.set_param3(0.0F);
  item.set_param4(0.0F);
  item.set_x(toDegE7(targetLocation.latitude));
  item.set_y(toDegE7(targetLocation.longitude));
  item.set_z(static_cast<float>(targetLocation.altitudeMeters));
  item.set_mission_type(kMissionTypeStandard);
}

} // namespace

void fillArmRequest(qt_uav::ArmRequest& request, bool force) {
  request.setForce(force ? 1U : 0U);
}

void fillArmRequest(native_uav::ArmRequest& request, bool force) {
  fillNativeForceRequest(request, force);
}

void fillArmRequest(native_usv::ArmRequest& request, bool force) {
  fillNativeForceRequest(request, force);
}

void fillDisarmRequest(qt_uav::DisarmRequest& request, bool force) {
  request.setForce(force ? 1U : 0U);
}

void fillDisarmRequest(native_uav::DisarmRequest& request, bool force) {
  fillNativeForceRequest(request, force);
}

void fillDisarmRequest(native_usv::DisarmRequest& request, bool force) {
  fillNativeForceRequest(request, force);
}

void fillTakeoffRequest(qt_uav::TakeoffRequest& request, double altitudeMeters) {
  request.setAltitude(static_cast<float>(altitudeMeters));
}

void fillTakeoffRequest(native_uav::TakeoffRequest& request, double altitudeMeters) {
  request.set_altitude(static_cast<float>(altitudeMeters));
}

void fillSetHomeRequest(qt_uav::SetHomeRequest& request,
                        const domain::navigation::GeoPoint& homePosition) {
  qt_uav::HomePosition mslPosition;
  mslPosition.setLatDeg(static_cast<float>(homePosition.latitude));
  mslPosition.setLonDeg(static_cast<float>(homePosition.longitude));
  mslPosition.setAltM(static_cast<float>(homePosition.altitudeMeters));
  mslPosition.setValid(kHomePositionValid);
  request.setMslPosition(std::move(mslPosition));
}

void fillSetHomeRequest(native_uav::SetHomeRequest& request,
                        const domain::navigation::GeoPoint& homePosition) {
  fillNativeSetHomeRequest(request, homePosition);
}

void fillSetHomeRequest(native_usv::SetHomeRequest& request,
                        const domain::navigation::GeoPoint& homePosition) {
  fillNativeSetHomeRequest(request, homePosition);
}

void fillGotoLocationRequest(qt_uav::GotoLocationRequest& request,
                             const domain::navigation::GeoPoint& targetLocation) {
  qt_uav::MissionItem item;
  item.setSeq(0U);
  item.setFrame(kMissionFrameGlobalRelativeAlt);
  item.setCommand(kMissionCommandNavWaypoint);
  item.setCurrent(kMissionCurrentTrue);
  item.setAutocontinue(kMissionAutoContinueTrue);
  item.setParam1(0.0F);
  item.setParam2(0.0F);
  item.setParam3(0.0F);
  item.setParam4(0.0F);
  item.setX(toDegE7(targetLocation.latitude));
  item.setY(toDegE7(targetLocation.longitude));
  item.setZ(static_cast<float>(targetLocation.altitudeMeters));
  item.setMissionType(kMissionTypeStandard);
  request.setItem(std::move(item));
}

void fillGotoLocationRequest(native_uav::GotoLocationRequest& request,
                             const domain::navigation::GeoPoint& targetLocation) {
  fillNativeGotoLocationRequest(request, targetLocation);
}

void fillGotoLocationRequest(native_usv::GotoLocationRequest& request,
                             const domain::navigation::GeoPoint& targetLocation) {
  fillNativeGotoLocationRequest(request, targetLocation);
}

} // namespace e2c::infrastructure::vehicle
