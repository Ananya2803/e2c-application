#pragma once

#include <QString>

namespace e2c::application::vehicle {

// Whether the vehicle command stack has a gRPC schema for this asset type, i.e. whether a
// VehicleCommandApi connection can be opened for it at all. UAV runs on either gRPC backend,
// USV on the native backend only; every other asset type has no backend. An empty id is
// treated as UAV, matching the command API's default.
bool hasVehicleCommandBackend(const QString& assetTypeId);

} // namespace e2c::application::vehicle
