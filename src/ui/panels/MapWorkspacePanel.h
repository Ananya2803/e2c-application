#pragma once

#include "ui/widgets/MapWidget.h"

#include <QWidget>

namespace e2c::ui::panels {

class MapWorkspacePanel : public QWidget {
public:
  explicit MapWorkspacePanel(QWidget* parent = nullptr);

private:
  widgets::MapWidget* mapWidget_ = nullptr;
};

} // namespace e2c::ui::panels
