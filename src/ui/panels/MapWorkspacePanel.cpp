#include "ui/panels/MapWorkspacePanel.h"

#include "ui/widgets/MapWidget.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

namespace e2c::ui::panels {

MapWorkspacePanel::MapWorkspacePanel(QWidget* parent) : QWidget(parent) {
  setMinimumWidth(500);

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(8);

  auto* toolColumn = new QWidget(this);
  toolColumn->setFixedWidth(88);
  auto* toolLayout = new QVBoxLayout(toolColumn);
  toolLayout->setContentsMargins(0, 24, 0, 0);
  toolLayout->setSpacing(8);
  toolLayout->addWidget(new QPushButton("+", toolColumn));
  toolLayout->addWidget(new QPushButton("-", toolColumn));
  toolLayout->addWidget(new QPushButton("Center", toolColumn));
  toolLayout->addWidget(new QPushButton("Focus", toolColumn));
  toolLayout->addWidget(new QPushButton("Home", toolColumn));
  toolLayout->addStretch();

  auto* mapWidget = new widgets::MapWidget(this);

  layout->addWidget(toolColumn);
  layout->addWidget(mapWidget, 1);
}

}  // namespace e2c::ui::panels
