#include "domain/assets/AssetTypes.h"

#include <stdexcept>

namespace e2c::domain::assets {

const std::vector<AssetTypeDefinition>& assetTypeDefinitions() {
  static const std::vector<AssetTypeDefinition> kDefinitions = {
      {"uav", "UAV", "UAV-BRAVO-02"},
      {"usv", "USV", "USV-BRAVO-02"},
      {"uuv", "UUV", "UUV-BRAVO-02"},
  };

  return kDefinitions;
}

const AssetTypeDefinition& defaultAssetTypeDefinition() {
  const auto& definitions = assetTypeDefinitions();

  if (definitions.empty()) {
    throw std::runtime_error("No asset types are registered.");
  }

  return definitions.front();
}

} // namespace e2c::domain::assets
