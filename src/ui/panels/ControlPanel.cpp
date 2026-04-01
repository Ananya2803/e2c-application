#include "ui/panels/ControlPanel.h"

#include <QFont>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace e2c::ui::panels {

namespace {

QLabel* makeSectionHeading(const QString& text, QWidget* parent) {
  auto* label = new QLabel(text, parent);
  QFont font = label->font();
  font.setBold(true);
  font.setPointSize(font.pointSize() + 2);
  label->setFont(font);
  return label;
}

void applyNativeButtonSizing(QPushButton* button) {
  button->setAutoDefault(false);
  button->setDefault(false);
  button->setAttribute(Qt::WA_MacSmallSize, true);
}

void applyNativeComboSizing(QComboBox* comboBox) {
  comboBox->setAttribute(Qt::WA_MacSmallSize, true);
}

} // namespace

ControlPanel::ControlPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(10, 10, 10, 10);
  layout->setSpacing(12);

  auto* vehicleTitle = makeSectionHeading("Selected Vehicle", this);
  auto* vehicleBox = new QGroupBox(this);
  auto* vehicleLayout = new QVBoxLayout(vehicleBox);
  vehicleLayout->setContentsMargins(12, 12, 12, 12);
  vehicleLayout->setSpacing(8);
  vehicleLayout->addWidget(new QLabel("Vehicle: UAV-VARUNA", vehicleBox));
  vehicleLayout->addWidget(new QLabel("Type: UAV", vehicleBox));

  auto* modeSelector = new QComboBox(vehicleBox);
  modeSelector->addItems({"Loiter", "Guided", "Mission", "RTL"});
  applyNativeComboSizing(modeSelector);
  vehicleLayout->addWidget(modeSelector);

  auto* masterArmTitle = makeSectionHeading("Master Arm", this);
  auto* masterArmBox = new QGroupBox(this);
  auto* masterArmLayout = new QHBoxLayout(masterArmBox);
  masterArmLayout->setContentsMargins(12, 12, 12, 12);
  masterArmLayout->setSpacing(10);
  auto* armButton = new QPushButton("Arm System", masterArmBox);
  auto* safeButton = new QPushButton("Safe", masterArmBox);
  applyNativeButtonSizing(armButton);
  applyNativeButtonSizing(safeButton);
  masterArmLayout->addWidget(armButton);
  masterArmLayout->addWidget(safeButton);

  auto* missionQueueTitle = makeSectionHeading("Mission Queue", this);
  auto* missionQueueBox = new QGroupBox(this);
  auto* missionQueueLayout = new QVBoxLayout(missionQueueBox);
  missionQueueLayout->setContentsMargins(12, 12, 12, 12);
  missionQueueLayout->setSpacing(10);
  auto* missionList = new QListWidget(missionQueueBox);
  missionQueueLayout->addWidget(new QLabel("Queue placeholder", missionQueueBox));
  missionQueueLayout->addWidget(missionList);

  auto* missionButtonRow = new QHBoxLayout;
  missionButtonRow->setSpacing(10);
  auto* skipCurrentButton = new QPushButton("Skip Current", missionQueueBox);
  auto* clearQueueButton = new QPushButton("Clear Queue", missionQueueBox);
  applyNativeButtonSizing(skipCurrentButton);
  applyNativeButtonSizing(clearQueueButton);
  missionButtonRow->addWidget(skipCurrentButton);
  missionButtonRow->addWidget(clearQueueButton);
  missionQueueLayout->addLayout(missionButtonRow);

  auto* tacticalTitle = makeSectionHeading("Tactical Commands", this);
  auto* tacticalBox = new QGroupBox(this);
  auto* tacticalLayout = new QGridLayout(tacticalBox);
  tacticalLayout->setContentsMargins(12, 12, 12, 12);
  tacticalLayout->setHorizontalSpacing(10);
  tacticalLayout->setVerticalSpacing(10);
  auto* takeoffButton = new QPushButton("Takeoff", tacticalBox);
  auto* landButton = new QPushButton("Land", tacticalBox);
  auto* loiterButton = new QPushButton("Loiter", tacticalBox);
  auto* rtlButton = new QPushButton("RTL", tacticalBox);
  applyNativeButtonSizing(takeoffButton);
  applyNativeButtonSizing(landButton);
  applyNativeButtonSizing(loiterButton);
  applyNativeButtonSizing(rtlButton);
  tacticalLayout->addWidget(takeoffButton, 0, 0);
  tacticalLayout->addWidget(landButton, 0, 1);
  tacticalLayout->addWidget(loiterButton, 1, 0);
  tacticalLayout->addWidget(rtlButton, 1, 1);

  auto* homePointTitle = makeSectionHeading("RTL Home Point", this);
  auto* homePointBox = new QGroupBox(this);
  auto* homePointLayout = new QVBoxLayout(homePointBox);
  homePointLayout->setContentsMargins(12, 12, 12, 12);
  homePointLayout->setSpacing(10);
  homePointLayout->addWidget(new QLabel("Home coordinates placeholder", homePointBox));

  auto* homeButtonRow = new QHBoxLayout;
  homeButtonRow->setSpacing(10);
  auto* setHereButton = new QPushButton("Set Here", homePointBox);
  auto* onMapButton = new QPushButton("On Map", homePointBox);
  auto* homeRtlButton = new QPushButton("RTL", homePointBox);
  applyNativeButtonSizing(setHereButton);
  applyNativeButtonSizing(onMapButton);
  applyNativeButtonSizing(homeRtlButton);
  homeButtonRow->addWidget(setHereButton);
  homeButtonRow->addWidget(onMapButton);
  homeButtonRow->addWidget(homeRtlButton);
  homePointLayout->addLayout(homeButtonRow);

  layout->addWidget(vehicleTitle);
  layout->addWidget(vehicleBox);
  layout->addWidget(masterArmTitle);
  layout->addWidget(masterArmBox);
  layout->addWidget(missionQueueTitle);
  layout->addWidget(missionQueueBox);
  layout->addWidget(tacticalTitle);
  layout->addWidget(tacticalBox);
  layout->addWidget(homePointTitle);
  layout->addWidget(homePointBox);
  layout->addStretch();
}

} // namespace e2c::ui::panels
