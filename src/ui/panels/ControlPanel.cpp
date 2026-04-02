#include "ui/panels/ControlPanel.h"

#include "ui/helpers/AssetDisplay.h"
#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"
#include "ui/widgets/ActionButtonGroup.h"

#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>

namespace e2c::ui::panels {

ControlPanel::ControlPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelPadding, theme::kPanelPadding, theme::kPanelPadding,
                             theme::kPanelPadding);
  layout->setSpacing(theme::kPanelSpacing);

  auto* vehicleTitle = helpers::makeSectionHeading("Selected Vehicle", this);
  auto* vehicleBox = new QGroupBox(this);
  vehicleBox->setAccessibleName("Selected Vehicle");
  auto* vehicleLayout = new QVBoxLayout(vehicleBox);
  vehicleLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                    theme::kPanelContentPadding, theme::kPanelContentPadding);
  vehicleLayout->setSpacing(theme::kCompactSpacing);
  selectedVehicleLabel_ = new QLabel("Vehicle: No asset selected", vehicleBox);
  selectedVehicleLabel_->setObjectName("selectedVehicleLabel");
  selectedVehicleTypeLabel_ = new QLabel("Type: --", vehicleBox);
  selectedVehicleTypeLabel_->setObjectName("selectedVehicleTypeLabel");
  vehicleLayout->addWidget(selectedVehicleLabel_);
  vehicleLayout->addWidget(selectedVehicleTypeLabel_);

  auto* modeSelector = new QComboBox(vehicleBox);
  modeSelector->addItems({"Loiter", "Guided", "Mission", "RTL"});
  helpers::applyNativeComboSizing(modeSelector);
  vehicleLayout->addWidget(modeSelector);

  auto* masterArmTitle = helpers::makeSectionHeading("Master Arm", this);
  auto* masterArmBox = new QGroupBox(this);
  masterArmBox->setAccessibleName("Master Arm");
  auto* masterArmLayout = new QVBoxLayout(masterArmBox);
  masterArmLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                      theme::kPanelContentPadding, theme::kPanelContentPadding);
  masterArmLayout->setSpacing(theme::kPanelContentSpacing);
  masterArmLayout->addWidget(new widgets::ActionButtonGroup(
      {{"armSystem", "Arm System"}, {"safe", "Safe"}}, 2, masterArmBox));

  auto* missionQueueTitle = helpers::makeSectionHeading("Mission Queue", this);
  auto* missionQueueBox = new QGroupBox(this);
  missionQueueBox->setAccessibleName("Mission Queue");
  auto* missionQueueLayout = new QVBoxLayout(missionQueueBox);
  missionQueueLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                         theme::kPanelContentPadding, theme::kPanelContentPadding);
  missionQueueLayout->setSpacing(theme::kPanelContentSpacing);
  auto* missionList = new QListWidget(missionQueueBox);
  missionQueueLayout->addWidget(new QLabel("Queue placeholder", missionQueueBox));
  missionQueueLayout->addWidget(missionList);

  missionQueueLayout->addWidget(new widgets::ActionButtonGroup(
      {{"skipCurrent", "Skip Current"}, {"clearQueue", "Clear Queue"}}, 2, missionQueueBox));

  auto* tacticalTitle = helpers::makeSectionHeading("Tactical Commands", this);
  auto* tacticalBox = new QGroupBox(this);
  tacticalBox->setAccessibleName("Tactical Commands");
  auto* tacticalLayout = new QVBoxLayout(tacticalBox);
  tacticalLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                     theme::kPanelContentPadding, theme::kPanelContentPadding);
  tacticalLayout->setSpacing(theme::kPanelContentSpacing);
  tacticalLayout->addWidget(new widgets::ActionButtonGroup(
      {{"takeoff", "Takeoff"}, {"land", "Land"}, {"loiter", "Loiter"}, {"rtl", "RTL"}}, 2,
      tacticalBox));

  auto* homePointTitle = helpers::makeSectionHeading("RTL Home Point", this);
  auto* homePointBox = new QGroupBox(this);
  homePointBox->setAccessibleName("RTL Home Point");
  auto* homePointLayout = new QVBoxLayout(homePointBox);
  homePointLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                      theme::kPanelContentPadding, theme::kPanelContentPadding);
  homePointLayout->setSpacing(theme::kPanelContentSpacing);
  homePointLayout->addWidget(new QLabel("Home coordinates placeholder", homePointBox));

  homePointLayout->addWidget(new widgets::ActionButtonGroup(
      {{"setHere", "Set Here"}, {"onMap", "On Map"}, {"homeRtl", "RTL"}}, 3, homePointBox));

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

void ControlPanel::clearSelectedAsset() {
  if (selectedVehicleLabel_ == nullptr || selectedVehicleTypeLabel_ == nullptr) {
    return;
  }

  selectedVehicleLabel_->setText("Vehicle: No asset selected");
  selectedVehicleTypeLabel_->setText("Type: --");
}

void ControlPanel::setSelectedAsset(const models::AssetLink& asset) {
  if (selectedVehicleLabel_ == nullptr || selectedVehicleTypeLabel_ == nullptr) {
    return;
  }

  selectedVehicleLabel_->setText(QString("Vehicle: %1").arg(asset.callsign));
  selectedVehicleTypeLabel_->setText(
      QString("Type: %1").arg(helpers::assetTypeDisplayName(asset.assetTypeId)));
}

} // namespace e2c::ui::panels
