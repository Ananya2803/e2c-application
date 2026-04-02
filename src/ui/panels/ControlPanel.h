#pragma once

#include "ui/models/AssetLink.h"

#include <QWidget>

class QLabel;

namespace e2c::ui::panels {

class ControlPanel : public QWidget {
public:
  explicit ControlPanel(QWidget* parent = nullptr);

  void clearSelectedAsset();
  void setSelectedAsset(const models::AssetLink& asset);

private:
  QLabel* selectedVehicleLabel_ = nullptr;
  QLabel* selectedVehicleTypeLabel_ = nullptr;
};

} // namespace e2c::ui::panels
