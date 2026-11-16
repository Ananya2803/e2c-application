#pragma once

#include "application/vehicle/VehicleCommandApi.h"

#include <QSet>
#include <QString>

#include <optional>
#include <vector>

namespace e2c::application::voice {

struct VoiceAssetInfo {
  QString assetId;
  QString callsign;
  QString assetTypeId;
  bool isSelected = false;
  bool isConnected = false;
  // Flattened VehicleControlProfile action IDs, supplied by the ui-side adapter so the
  // application layer never depends on ui/models.
  QSet<QString> supportedActionIds;
  std::optional<vehicle::TelemetrySnapshot> telemetry;
};

// Bridge to the per-asset VehicleCommandApi instances owned by the UI shell. Implementations
// must resolve pointers live on every call — an asset (and its api) can disappear at any time.
class AssetDirectory {
public:
  virtual ~AssetDirectory() = default;

  virtual std::vector<VoiceAssetInfo> listAssets() const = 0;
  virtual vehicle::VehicleCommandApi* apiForCallsign(const QString& callsign) = 0;
};

} // namespace e2c::application::voice
