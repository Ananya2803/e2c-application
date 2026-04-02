#include "ui/panels/ControlPanel.h"

#include "domain/assets/AssetTypes.h"
#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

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

QString assetTypeDisplayName(const QString& assetTypeId) {
  for (const auto& assetType : domain::assets::assetTypeDefinitions()) {
    if (QString::fromStdString(assetType.id) == assetTypeId) {
      return QString::fromStdString(assetType.displayName);
    }
  }

  return assetTypeId.toUpper();
}

} // namespace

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
  auto* masterArmLayout = new QHBoxLayout(masterArmBox);
  masterArmLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                      theme::kPanelContentPadding, theme::kPanelContentPadding);
  masterArmLayout->setSpacing(theme::kPanelContentSpacing);
  auto* armButton = new QPushButton("Arm System", masterArmBox);
  auto* safeButton = new QPushButton("Safe", masterArmBox);
  helpers::applyNativeButtonSizing(armButton);
  helpers::applyNativeButtonSizing(safeButton);
  masterArmLayout->addWidget(armButton);
  masterArmLayout->addWidget(safeButton);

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

  auto* missionButtonRow = new QHBoxLayout;
  missionButtonRow->setSpacing(theme::kPanelContentSpacing);
  auto* skipCurrentButton = new QPushButton("Skip Current", missionQueueBox);
  auto* clearQueueButton = new QPushButton("Clear Queue", missionQueueBox);
  helpers::applyNativeButtonSizing(skipCurrentButton);
  helpers::applyNativeButtonSizing(clearQueueButton);
  missionButtonRow->addWidget(skipCurrentButton);
  missionButtonRow->addWidget(clearQueueButton);
  missionQueueLayout->addLayout(missionButtonRow);

  auto* tacticalTitle = helpers::makeSectionHeading("Tactical Commands", this);
  auto* tacticalBox = new QGroupBox(this);
  tacticalBox->setAccessibleName("Tactical Commands");
  auto* tacticalLayout = new QGridLayout(tacticalBox);
  tacticalLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                     theme::kPanelContentPadding, theme::kPanelContentPadding);
  tacticalLayout->setHorizontalSpacing(theme::kPanelContentSpacing);
  tacticalLayout->setVerticalSpacing(theme::kPanelContentSpacing);
  auto* takeoffButton = new QPushButton("Takeoff", tacticalBox);
  auto* landButton = new QPushButton("Land", tacticalBox);
  auto* loiterButton = new QPushButton("Loiter", tacticalBox);
  auto* rtlButton = new QPushButton("RTL", tacticalBox);
  helpers::applyNativeButtonSizing(takeoffButton);
  helpers::applyNativeButtonSizing(landButton);
  helpers::applyNativeButtonSizing(loiterButton);
  helpers::applyNativeButtonSizing(rtlButton);
  tacticalLayout->addWidget(takeoffButton, 0, 0);
  tacticalLayout->addWidget(landButton, 0, 1);
  tacticalLayout->addWidget(loiterButton, 1, 0);
  tacticalLayout->addWidget(rtlButton, 1, 1);

  auto* homePointTitle = helpers::makeSectionHeading("RTL Home Point", this);
  auto* homePointBox = new QGroupBox(this);
  homePointBox->setAccessibleName("RTL Home Point");
  auto* homePointLayout = new QVBoxLayout(homePointBox);
  homePointLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                      theme::kPanelContentPadding, theme::kPanelContentPadding);
  homePointLayout->setSpacing(theme::kPanelContentSpacing);
  homePointLayout->addWidget(new QLabel("Home coordinates placeholder", homePointBox));

  auto* homeButtonRow = new QHBoxLayout;
  homeButtonRow->setSpacing(theme::kPanelContentSpacing);
  auto* setHereButton = new QPushButton("Set Here", homePointBox);
  auto* onMapButton = new QPushButton("On Map", homePointBox);
  auto* homeRtlButton = new QPushButton("RTL", homePointBox);
  helpers::applyNativeButtonSizing(setHereButton);
  helpers::applyNativeButtonSizing(onMapButton);
  helpers::applyNativeButtonSizing(homeRtlButton);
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

void ControlPanel::setSelectedAsset(const models::AssetLink& asset) {
  if (selectedVehicleLabel_ == nullptr || selectedVehicleTypeLabel_ == nullptr) {
    return;
  }

  selectedVehicleLabel_->setText(QString("Vehicle: %1").arg(asset.callsign));
  selectedVehicleTypeLabel_->setText(
      QString("Type: %1").arg(assetTypeDisplayName(asset.assetTypeId)));
}

} // namespace e2c::ui::panels
