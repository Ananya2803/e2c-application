#pragma once

#include <QString>
#include <QStringList>

#include <vector>

namespace e2c::ui::models {

struct ControlActionSpec {
  QString id;
  QString label;
  bool enabled = true;
};

struct ControlActionGroupSpec {
  std::vector<ControlActionSpec> actions;
  int columnCount = 1;
};

struct VehicleControlProfile {
  QStringList modeOptions;
  QString defaultMode;
  ControlActionGroupSpec masterArm;
  ControlActionGroupSpec missionQueue;
  ControlActionGroupSpec tactical;
  ControlActionGroupSpec homePoint;
};

const VehicleControlProfile& defaultVehicleControlProfile();
const VehicleControlProfile& vehicleControlProfileForAssetType(const QString& assetTypeId);

} // namespace e2c::ui::models
