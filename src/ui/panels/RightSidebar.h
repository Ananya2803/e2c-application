#pragma once

#include "ui/models/AssetLink.h"

#include <QWidget>

namespace e2c::ui::panels {
class ControlPanel;
}

namespace e2c::ui::panels {

class RightSidebar : public QWidget {
  Q_OBJECT

public:
  explicit RightSidebar(QWidget* parent = nullptr);

  void clearSelectedAsset();
  void setSelectedAsset(const models::AssetLink& asset);

signals:
  void controlActionRequested(const QString& actionId, const models::AssetLink& asset);
  void modeChangeRequested(const QString& mode, const models::AssetLink& asset);

private:
  ControlPanel* controlPanel_ = nullptr;
};

} // namespace e2c::ui::panels
