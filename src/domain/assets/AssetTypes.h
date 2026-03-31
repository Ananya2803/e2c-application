#pragma once

#include <string>
#include <vector>

namespace e2c::domain::assets {

struct AssetTypeDefinition {
  std::string id;
  std::string displayName;
  std::string exampleCallsign;
};

const std::vector<AssetTypeDefinition>& assetTypeDefinitions();
const AssetTypeDefinition& defaultAssetTypeDefinition();

} // namespace e2c::domain::assets
