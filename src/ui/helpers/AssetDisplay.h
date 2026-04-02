#pragma once

#include "domain/assets/AssetTypes.h"

#include <QString>

namespace e2c::ui::helpers {

inline QString assetTypeDisplayName(const QString& assetTypeId) {
  for (const auto& assetType : domain::assets::assetTypeDefinitions()) {
    if (QString::fromStdString(assetType.id) == assetTypeId) {
      return QString::fromStdString(assetType.displayName);
    }
  }

  return assetTypeId;
}

} // namespace e2c::ui::helpers
