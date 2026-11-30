#pragma once

#include "application/fleet/FleetService.h"
#include "domain/assets/AssetTypes.h"
#include "ui/theme/Theme.h"

#include <QString>

namespace e2c::ui::helpers {

// Battery colour: red below 20 %, amber below 35 %, green otherwise.
inline theme::Tone batteryTone(double percent) {
  if (percent < 20.0) {
    return theme::Tone::Critical;
  }
  return percent < 35.0 ? theme::Tone::Caution : theme::Tone::Nominal;
}

// Link colour: green live, amber stale or connecting, red lost or failed, grey offline.
inline theme::Tone linkStateTone(application::fleet::LinkState state) {
  using application::fleet::LinkState;
  switch (state) {
  case LinkState::Live:
    return theme::Tone::Nominal;
  case LinkState::Stale:
  case LinkState::Connecting:
    return theme::Tone::Caution;
  case LinkState::Lost:
  case LinkState::Failed:
    return theme::Tone::Critical;
  case LinkState::Offline:
    break;
  }
  return theme::Tone::Offline;
}

inline QString assetTypeDisplayName(const QString& assetTypeId) {
  for (const auto& assetType : domain::assets::assetTypeDefinitions()) {
    if (QString::fromStdString(assetType.id) == assetTypeId) {
      return QString::fromStdString(assetType.displayName);
    }
  }

  return assetTypeId;
}

} // namespace e2c::ui::helpers
