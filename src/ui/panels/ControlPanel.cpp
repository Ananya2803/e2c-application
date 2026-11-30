#include "ui/panels/ControlPanel.h"

#include "application/vehicle/VehicleCommandSupport.h"
#include "ui/helpers/AssetDisplay.h"
#include "ui/helpers/WidgetStyling.h"
#include "ui/models/VehicleControlProfile.h"
#include "ui/theme/Theme.h"
#include "ui/theme/UiTokens.h"
#include "ui/widgets/ActionButtonGroup.h"

#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace e2c::ui::panels {

namespace {

std::vector<widgets::ActionButtonGroup::ActionSpec>
makeActionSpecs(const std::vector<models::ControlActionSpec>& actions) {
  std::vector<widgets::ActionButtonGroup::ActionSpec> actionSpecs;
  actionSpecs.reserve(actions.size());

  for (const auto& action : actions) {
    actionSpecs.push_back({action.id, action.label, action.enabled});
  }

  return actionSpecs;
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
  commandLockLabel_ = new QLabel(vehicleBox);
  commandLockLabel_->setObjectName("individualCommandLockLabel");
  commandLockLabel_->setWordWrap(true);
  theme::setTone(commandLockLabel_, theme::Tone::Caution);
  commandLockLabel_->setVisible(false);
  vehicleLayout->addWidget(selectedVehicleLabel_);
  vehicleLayout->addWidget(selectedVehicleTypeLabel_);
  vehicleLayout->addWidget(commandLockLabel_);

  modeSelector_ = new QComboBox(vehicleBox);
  modeSelector_->setObjectName("controlPanelModeSelector");
  helpers::applyNativeComboSizing(modeSelector_);
  vehicleLayout->addWidget(modeSelector_);
  connect(modeSelector_, &QComboBox::currentTextChanged, this, [this](const QString& mode) {
    if (!selectedAsset_.has_value() || mode.isEmpty()) {
      return;
    }

    emit modeChangeRequested(mode, *selectedAsset_);
  });

  auto* masterArmTitle = helpers::makeSectionHeading("Master Arm", this);
  auto* masterArmBox = new QGroupBox(this);
  masterArmBox->setAccessibleName("Master Arm");
  auto* masterArmLayout = new QVBoxLayout(masterArmBox);
  masterArmLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                      theme::kPanelContentPadding, theme::kPanelContentPadding);
  masterArmLayout->setSpacing(theme::kPanelContentSpacing);
  masterArmActions_ = new widgets::ActionButtonGroup({}, 2, masterArmBox);
  masterArmActions_->setObjectName("masterArmActions");
  masterArmLayout->addWidget(masterArmActions_);

  auto* missionQueueTitle = helpers::makeSectionHeading("Mission Queue", this);
  auto* missionQueueBox = new QGroupBox(this);
  missionQueueBox->setAccessibleName("Mission Queue");
  auto* missionQueueLayout = new QVBoxLayout(missionQueueBox);
  missionQueueLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                         theme::kPanelContentPadding, theme::kPanelContentPadding);
  missionQueueLayout->setSpacing(theme::kPanelContentSpacing);
  missionQueuePlaceholderLabel_ = new QLabel("Queue placeholder", missionQueueBox);
  missionQueuePlaceholderLabel_->setObjectName("missionQueuePlaceholderLabel");
  missionQueueList_ = new QListWidget(missionQueueBox);
  missionQueueList_->setObjectName("missionQueueList");
  missionQueueLayout->addWidget(missionQueuePlaceholderLabel_);
  missionQueueLayout->addWidget(missionQueueList_);

  missionQueueActions_ = new widgets::ActionButtonGroup({}, 2, missionQueueBox);
  missionQueueActions_->setObjectName("missionQueueActions");
  missionQueueLayout->addWidget(missionQueueActions_);

  auto* tacticalTitle = helpers::makeSectionHeading("Tactical Commands", this);
  auto* tacticalBox = new QGroupBox(this);
  tacticalBox->setAccessibleName("Tactical Commands");
  auto* tacticalLayout = new QVBoxLayout(tacticalBox);
  tacticalLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                     theme::kPanelContentPadding, theme::kPanelContentPadding);
  tacticalLayout->setSpacing(theme::kPanelContentSpacing);
  tacticalEmptyHint_ = new QLabel(tacticalBox);
  tacticalEmptyHint_->setObjectName("controlPanelEmptyHint");
  tacticalEmptyHint_->setWordWrap(true);
  tacticalLayout->addWidget(tacticalEmptyHint_);
  tacticalActions_ = new widgets::ActionButtonGroup({}, 2, tacticalBox);
  tacticalActions_->setObjectName("tacticalActions");
  tacticalLayout->addWidget(tacticalActions_);

  auto* homePointTitle = helpers::makeSectionHeading("RTL Home Point", this);
  auto* homePointBox = new QGroupBox(this);
  homePointBox->setAccessibleName("RTL Home Point");
  auto* homePointLayout = new QVBoxLayout(homePointBox);
  homePointLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                      theme::kPanelContentPadding, theme::kPanelContentPadding);
  homePointLayout->setSpacing(theme::kPanelContentSpacing);
  auto* homePointSummary =
      new QLabel("Set the return point from the vehicle's position or the map.", homePointBox);
  homePointSummary->setObjectName("homePointSummaryLabel");
  homePointSummary->setWordWrap(true);
  homePointLayout->addWidget(homePointSummary);

  homePointActions_ = new widgets::ActionButtonGroup({}, 3, homePointBox);
  homePointActions_->setObjectName("homePointActions");
  homePointLayout->addWidget(homePointActions_);

  // One clear prompt while nothing is selected, rather than every section's disabled buttons.
  noSelectionState_ = new QLabel("<b>No vehicle selected</b><br>Select an asset in the roster to "
                                 "arm it, change its mode and send commands.",
                                 this);
  noSelectionState_->setObjectName("controlPanelNoSelection");
  noSelectionState_->setAlignment(Qt::AlignCenter);
  noSelectionState_->setWordWrap(true);

  vehicleSections_ = new QWidget(this);
  auto* sectionsLayout = new QVBoxLayout(vehicleSections_);
  sectionsLayout->setContentsMargins(0, 0, 0, 0);
  sectionsLayout->setSpacing(theme::kPanelSpacing);
  for (QWidget* section : std::initializer_list<QWidget*>{
           vehicleTitle, vehicleBox, masterArmTitle, masterArmBox, missionQueueTitle,
           missionQueueBox, tacticalTitle, tacticalBox, homePointTitle, homePointBox}) {
    sectionsLayout->addWidget(section);
  }

  layout->addWidget(noSelectionState_);
  layout->addWidget(vehicleSections_);
  layout->addStretch();

  auto bindActionGroup = [this](widgets::ActionButtonGroup* actionGroup) {
    connect(actionGroup, &widgets::ActionButtonGroup::actionTriggered, this,
            [this](const QString& actionId) {
              if (!selectedAsset_.has_value()) {
                return;
              }

              emit controlActionRequested(actionId, *selectedAsset_);
            });
  };

  bindActionGroup(masterArmActions_);
  bindActionGroup(missionQueueActions_);
  bindActionGroup(tacticalActions_);
  bindActionGroup(homePointActions_);

  clearSelectedAsset();
}

void ControlPanel::applyControlProfile(const models::AssetLink* asset) {
  const auto& profile = asset != nullptr
                            ? models::vehicleControlProfileForAssetType(asset->assetTypeId)
                            : models::defaultVehicleControlProfile();
  // The profile is still shown for an asset type without a command backend, but never as usable.
  const bool commandsAvailable = asset != nullptr && individualCommandsEnabled_ &&
                                 application::vehicle::hasVehicleCommandBackend(asset->assetTypeId);

  if (modeSelector_ != nullptr) {
    const QSignalBlocker blocker(modeSelector_);
    modeSelector_->clear();
    modeSelector_->addItems(profile.modeOptions);
    modeSelector_->setEnabled(commandsAvailable && !profile.modeOptions.isEmpty());

    if (!profile.defaultMode.isEmpty()) {
      const int modeIndex = modeSelector_->findText(profile.defaultMode);
      if (modeIndex >= 0) {
        modeSelector_->setCurrentIndex(modeIndex);
      }
    } else if (modeSelector_->count() > 0) {
      modeSelector_->setCurrentIndex(0);
    }
  }

  if (masterArmActions_ != nullptr) {
    masterArmActions_->setActions(makeActionSpecs(profile.masterArm.actions),
                                  profile.masterArm.columnCount);
    masterArmActions_->setEnabled(commandsAvailable && !profile.masterArm.actions.empty());
  }

  if (missionQueueActions_ != nullptr) {
    missionQueueActions_->setActions(makeActionSpecs(profile.missionQueue.actions),
                                     profile.missionQueue.columnCount);
    missionQueueActions_->setEnabled(commandsAvailable && !profile.missionQueue.actions.empty());
  }

  if (tacticalActions_ != nullptr) {
    tacticalActions_->setActions(makeActionSpecs(profile.tactical.actions),
                                 profile.tactical.columnCount);
    tacticalActions_->setEnabled(commandsAvailable && !profile.tactical.actions.empty());
  }

  if (tacticalEmptyHint_ != nullptr) {
    tacticalEmptyHint_->setText(asset == nullptr ? "Select an asset to see its commands."
                                                 : "No tactical commands for this vehicle type.");
    tacticalEmptyHint_->setVisible(profile.tactical.actions.empty());
  }

  if (homePointActions_ != nullptr) {
    homePointActions_->setActions(makeActionSpecs(profile.homePoint.actions),
                                  profile.homePoint.columnCount);
    homePointActions_->setEnabled(commandsAvailable && !profile.homePoint.actions.empty());
  }
}

void ControlPanel::clearSelectedAsset() {
  if (selectedVehicleLabel_ == nullptr || selectedVehicleTypeLabel_ == nullptr) {
    return;
  }

  selectedAsset_.reset();
  individualCommandsEnabled_ = true;
  selectedVehicleLabel_->setText("Vehicle: No asset selected");
  selectedVehicleTypeLabel_->setText("Type: --");
  if (commandLockLabel_ != nullptr) {
    commandLockLabel_->clear();
    commandLockLabel_->setVisible(false);
  }
  applyControlProfile(nullptr);
  setMissionQueueEntries({}, "Select an asset to view mission queue.");
  vehicleSections_->setVisible(false);
  noSelectionState_->setVisible(true);
}

void ControlPanel::setSelectedAsset(const models::AssetLink& asset) {
  if (selectedVehicleLabel_ == nullptr || selectedVehicleTypeLabel_ == nullptr) {
    return;
  }

  selectedAsset_ = asset;
  selectedVehicleLabel_->setText(QString("Vehicle: %1").arg(asset.callsign));
  selectedVehicleTypeLabel_->setText(
      QString("Type: %1%2")
          .arg(helpers::assetTypeDisplayName(asset.assetTypeId),
               application::vehicle::hasVehicleCommandBackend(asset.assetTypeId)
                   ? QString()
                   : QString(" (not supported yet)")));
  applyControlProfile(&asset);
  setMissionQueueEntries({}, "No mission uploaded.");
  noSelectionState_->setVisible(false);
  vehicleSections_->setVisible(true);
}

void ControlPanel::setIndividualCommandsEnabled(bool enabled, const QString& reason) {
  if (individualCommandsEnabled_ == enabled && commandLockLabel_ != nullptr &&
      commandLockLabel_->text() == reason) {
    return;
  }
  individualCommandsEnabled_ = enabled;
  if (commandLockLabel_ != nullptr) {
    commandLockLabel_->setText(reason);
    commandLockLabel_->setVisible(!enabled && !reason.isEmpty());
  }
  applyControlProfile(selectedAsset_.has_value() ? &*selectedAsset_ : nullptr);
}

void ControlPanel::setMissionQueueEntries(const QStringList& entries,
                                          const QString& placeholderText) {
  if (missionQueueList_ == nullptr || missionQueuePlaceholderLabel_ == nullptr) {
    return;
  }

  missionQueueList_->clear();
  missionQueueList_->addItems(entries);
  missionQueuePlaceholderLabel_->setText(placeholderText);
  missionQueuePlaceholderLabel_->setVisible(entries.isEmpty());
  missionQueueList_->setEnabled(!entries.isEmpty());
  missionQueueList_->setVisible(!entries.isEmpty());
}

} // namespace e2c::ui::panels
