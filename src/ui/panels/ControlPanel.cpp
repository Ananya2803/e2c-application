#include "ui/panels/ControlPanel.h"

#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace e2c::ui::panels {

ControlPanel::ControlPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(8, 8, 8, 8);
  layout->setSpacing(8);

  auto* vehicleBox = new QGroupBox("Selected Vehicle", this);
  auto* vehicleLayout = new QVBoxLayout(vehicleBox);
  vehicleLayout->addWidget(new QLabel("Vehicle: UAV-VARUNA", vehicleBox));
  vehicleLayout->addWidget(new QLabel("Type: UAV", vehicleBox));

  auto* modeSelector = new QComboBox(vehicleBox);
  modeSelector->addItems({"Loiter", "Guided", "Mission", "RTL"});
  vehicleLayout->addWidget(modeSelector);

  auto* masterArmBox = new QGroupBox("Master Arm", this);
  auto* masterArmLayout = new QHBoxLayout(masterArmBox);
  masterArmLayout->addWidget(new QPushButton("Arm System", masterArmBox));
  masterArmLayout->addWidget(new QPushButton("Safe", masterArmBox));

  auto* missionQueueBox = new QGroupBox("Mission Queue", this);
  auto* missionQueueLayout = new QVBoxLayout(missionQueueBox);
  auto* missionList = new QListWidget(missionQueueBox);
  missionQueueLayout->addWidget(new QLabel("Queue placeholder", missionQueueBox));
  missionQueueLayout->addWidget(missionList);

  auto* missionButtonRow = new QHBoxLayout;
  missionButtonRow->addWidget(new QPushButton("Skip Current", missionQueueBox));
  missionButtonRow->addWidget(new QPushButton("Clear Queue", missionQueueBox));
  missionQueueLayout->addLayout(missionButtonRow);

  auto* tacticalBox = new QGroupBox("Tactical Commands", this);
  auto* tacticalLayout = new QGridLayout(tacticalBox);
  tacticalLayout->addWidget(new QPushButton("Takeoff", tacticalBox), 0, 0);
  tacticalLayout->addWidget(new QPushButton("Land", tacticalBox), 0, 1);
  tacticalLayout->addWidget(new QPushButton("Loiter", tacticalBox), 1, 0);
  tacticalLayout->addWidget(new QPushButton("RTL", tacticalBox), 1, 1);

  auto* homePointBox = new QGroupBox("RTL Home Point", this);
  auto* homePointLayout = new QVBoxLayout(homePointBox);
  homePointLayout->addWidget(new QLabel("Home coordinates placeholder", homePointBox));

  auto* homeButtonRow = new QHBoxLayout;
  homeButtonRow->addWidget(new QPushButton("Set Here", homePointBox));
  homeButtonRow->addWidget(new QPushButton("On Map", homePointBox));
  homeButtonRow->addWidget(new QPushButton("RTL", homePointBox));
  homePointLayout->addLayout(homeButtonRow);

  layout->addWidget(vehicleBox);
  layout->addWidget(masterArmBox);
  layout->addWidget(missionQueueBox);
  layout->addWidget(tacticalBox);
  layout->addWidget(homePointBox);
  layout->addStretch();
}

}  // namespace e2c::ui::panels
