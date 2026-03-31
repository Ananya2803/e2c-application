#include "ui/panels/MapWorkspacePanel.h"

#include <QHBoxLayout>

namespace e2c::ui::panels {

MapWorkspacePanel::MapWorkspacePanel(QWidget* parent) : QWidget(parent) {
  setMinimumWidth(500);

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  mapWidget_ = new widgets::MapWidget(this);
  layout->addWidget(mapWidget_, 1);
}

} // namespace e2c::ui::panels
