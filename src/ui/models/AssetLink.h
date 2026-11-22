#pragma once

#include "application/fleet/AssetLink.h"

// The asset link type is owned by the application layer (application/fleet) so FleetService can
// hold it; the UI keeps using it under its existing ui::models names.
namespace e2c::ui::models {

using application::fleet::AssetLink;
using application::fleet::assetLinksMatch;
using application::fleet::grpcEndpointForAsset;
using application::fleet::networkEndpointKey;
using application::fleet::requiresTargetEndpoint;

} // namespace e2c::ui::models
