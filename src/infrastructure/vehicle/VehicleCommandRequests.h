#pragma once

#include "command.pb.h"
#include "domain/navigation/GeoPoint.h"
#include "e2c/gcs/asset/uav/common/command.qpb.h"
#include "usv/command.pb.h"

// Fills the request message of a vehicle command for each backend that can send it: the Qt
// gRPC client (UAV) and the native gRPC UAV and USV services. Each command has one overload per
// request type, so the three wire requests are built from the same arguments in one place.
// Commands whose request has no fields (land, return, hold, mission start/pause/resume/delete)
// need no filler.
namespace e2c::infrastructure::vehicle {

void fillArmRequest(::e2c::gcs::asset::uav::common::ArmRequest& request, bool force);
void fillArmRequest(::e2c::nativegrpc::asset::uav::common::ArmRequest& request, bool force);
void fillArmRequest(::e2c::nativegrpc::asset::usv::common::ArmRequest& request, bool force);

void fillDisarmRequest(::e2c::gcs::asset::uav::common::DisarmRequest& request, bool force);
void fillDisarmRequest(::e2c::nativegrpc::asset::uav::common::DisarmRequest& request, bool force);
void fillDisarmRequest(::e2c::nativegrpc::asset::usv::common::DisarmRequest& request, bool force);

// The USV service has no takeoff RPC.
void fillTakeoffRequest(::e2c::gcs::asset::uav::common::TakeoffRequest& request,
                        double altitudeMeters);
void fillTakeoffRequest(::e2c::nativegrpc::asset::uav::common::TakeoffRequest& request,
                        double altitudeMeters);

// The Qt request carries the home latitude/longitude at float precision; the native requests
// keep the full double.
void fillSetHomeRequest(::e2c::gcs::asset::uav::common::SetHomeRequest& request,
                        const domain::navigation::GeoPoint& homePosition);
void fillSetHomeRequest(::e2c::nativegrpc::asset::uav::common::SetHomeRequest& request,
                        const domain::navigation::GeoPoint& homePosition);
void fillSetHomeRequest(::e2c::nativegrpc::asset::usv::common::SetHomeRequest& request,
                        const domain::navigation::GeoPoint& homePosition);

// A go-to is sent as a single current, auto-continue NAV_WAYPOINT mission item in the
// relative-altitude global frame, with the position in degE7.
void fillGotoLocationRequest(::e2c::gcs::asset::uav::common::GotoLocationRequest& request,
                             const domain::navigation::GeoPoint& targetLocation);
void fillGotoLocationRequest(::e2c::nativegrpc::asset::uav::common::GotoLocationRequest& request,
                             const domain::navigation::GeoPoint& targetLocation);
void fillGotoLocationRequest(::e2c::nativegrpc::asset::usv::common::GotoLocationRequest& request,
                             const domain::navigation::GeoPoint& targetLocation);

} // namespace e2c::infrastructure::vehicle
