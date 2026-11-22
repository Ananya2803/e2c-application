#include "ui/panels/SwarmPanel.h"

#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/Theme.h"
#include "ui/theme/UiTokens.h"

#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <cmath>

namespace e2c::ui::panels {

SwarmPanel::SwarmPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                             theme::kPanelContentPadding, theme::kPanelContentPadding);
  layout->setSpacing(theme::kPanelContentSpacing);

  layout->addWidget(helpers::makeSectionHeading("Swarm Groups", this));
  groupCombo_ = new QComboBox(this);
  groupCombo_->setObjectName("swarmGroupCombo");
  connect(groupCombo_, &QComboBox::currentIndexChanged, this,
          [this](int) { refreshSelectedGroup(); });
  layout->addWidget(groupCombo_);

  auto* summaryBox = new QGroupBox("Status", this);
  auto* summaryLayout = new QVBoxLayout(summaryBox);
  stateLabel_ = new QLabel("No swarm groups", summaryBox);
  stateLabel_->setObjectName("swarmStateLabel");
  statusLabel_ = new QLabel(summaryBox);
  statusLabel_->setObjectName("swarmStatusLabel");
  statusLabel_->setWordWrap(true);
  destinationLabel_ = new QLabel("Destination: not set", summaryBox);
  destinationLabel_->setWordWrap(true);
  errorLabel_ = new QLabel(summaryBox);
  errorLabel_->setObjectName("swarmErrorLabel");
  errorLabel_->setWordWrap(true);
  theme::setTone(errorLabel_, theme::Tone::Critical);
  summaryLayout->addWidget(stateLabel_);
  summaryLayout->addWidget(statusLabel_);
  summaryLayout->addWidget(destinationLabel_);
  summaryLayout->addWidget(errorLabel_);
  layout->addWidget(summaryBox);

  memberList_ = new QListWidget(this);
  memberList_->setObjectName("swarmMemberList");
  memberList_->setMinimumHeight(90);
  layout->addWidget(memberList_);

  auto* form = new QFormLayout;
  separationSpin_ = new QDoubleSpinBox(this);
  separationSpin_->setObjectName("swarmSeparationSpin");
  separationSpin_->setRange(3.0, 100.0);
  separationSpin_->setSuffix(" m");
  separationSpin_->setDecimals(1);
  form->addRow("Separation", separationSpin_);
  maximumSpeedSpin_ = new QDoubleSpinBox(this);
  maximumSpeedSpin_->setObjectName("swarmMaximumSpeedSpin");
  maximumSpeedSpin_->setRange(0.5, 20.0);
  maximumSpeedSpin_->setSuffix(" m/s");
  maximumSpeedSpin_->setDecimals(1);
  form->addRow("Maximum speed", maximumSpeedSpin_);
  altitudeRow_ = new QWidget(this);
  auto* altitudeLayout = new QHBoxLayout(altitudeRow_);
  altitudeLayout->setContentsMargins(0, 0, 0, 0);
  relativeAltitudeSpin_ = new QDoubleSpinBox(altitudeRow_);
  relativeAltitudeSpin_->setObjectName("swarmRelativeAltitudeSpin");
  relativeAltitudeSpin_->setRange(domain::swarm::kMinimumUavRelativeAltitudeMeters, 1000.0);
  relativeAltitudeSpin_->setValue(domain::swarm::kMinimumUavRelativeAltitudeMeters);
  relativeAltitudeSpin_->setSuffix(" m");
  relativeAltitudeSpin_->setDecimals(1);
  relativeAltitudeSpin_->setToolTip(
      "Altitude above each UAV's own home position. Entering 10 m aligns every member to 10 m "
      "relative altitude.");
  altitudeLayout->addWidget(relativeAltitudeSpin_);
  form->addRow("Altitude above home", altitudeRow_);
  layout->addLayout(form);

  auto* firstActions = new QHBoxLayout;
  auto* createButton = new QPushButton("Create", this);
  createButton->setObjectName("createSwarmButton");
  deleteButton_ = new QPushButton("Delete", this);
  deleteButton_->setObjectName("deleteSwarmButton");
  connect(createButton, &QPushButton::clicked, this, &SwarmPanel::createRequested);
  connect(deleteButton_, &QPushButton::clicked, this,
          [this]() { emit deleteRequested(selectedGroupId()); });
  firstActions->addWidget(createButton);
  firstActions->addWidget(deleteButton_);
  layout->addLayout(firstActions);

  destinationButton_ = new QPushButton("Set Destination on Map", this);
  destinationButton_->setObjectName("setSwarmDestinationButton");
  connect(destinationButton_, &QPushButton::clicked, this, [this]() {
    emit setDestinationRequested(selectedGroupId(), commonRelativeAltitudeMeters());
  });
  layout->addWidget(destinationButton_);

  auto* flightActions = new QHBoxLayout;
  armButton_ = new QPushButton("Arm", this);
  armButton_->setObjectName("armSwarmButton");
  takeoffButton_ = new QPushButton("Take Off", this);
  takeoffButton_->setObjectName("takeoffSwarmButton");
  landButton_ = new QPushButton("Land", this);
  landButton_->setObjectName("landSwarmButton");
  disarmButton_ = new QPushButton("Disarm", this);
  disarmButton_->setObjectName("disarmSwarmButton");
  connect(armButton_, &QPushButton::clicked, this,
          [this]() { emit armRequested(selectedGroupId()); });
  connect(takeoffButton_, &QPushButton::clicked, this,
          [this]() { emit takeoffRequested(selectedGroupId(), relativeAltitudeSpin_->value()); });
  connect(landButton_, &QPushButton::clicked, this,
          [this]() { emit landRequested(selectedGroupId()); });
  connect(disarmButton_, &QPushButton::clicked, this,
          [this]() { emit disarmRequested(selectedGroupId()); });
  flightActions->addWidget(armButton_);
  flightActions->addWidget(takeoffButton_);
  flightActions->addWidget(landButton_);
  flightActions->addWidget(disarmButton_);
  layout->addLayout(flightActions);

  auto* runActions = new QHBoxLayout;
  startButton_ = new QPushButton("Start", this);
  startButton_->setObjectName("startSwarmButton");
  returnToLaunchButton_ = new QPushButton("RTL to Set Homes", this);
  returnToLaunchButton_->setObjectName("returnSwarmButton");
  returnToLaunchButton_->setToolTip(
      "Stop boids guidance and command every member's autopilot to return to its configured "
      "vehicle home.");
  stopButton_ = new QPushButton("Hold Swarm", this);
  stopButton_->setObjectName("stopSwarmButton");
  connect(startButton_, &QPushButton::clicked, this, [this]() {
    emit startRequested(selectedGroupId(), separationSpin_->value(), maximumSpeedSpin_->value(),
                        commonRelativeAltitudeMeters());
  });
  connect(returnToLaunchButton_, &QPushButton::clicked, this,
          [this]() { emit returnToLaunchRequested(selectedGroupId()); });
  connect(stopButton_, &QPushButton::clicked, this,
          [this]() { emit stopRequested(selectedGroupId()); });
  runActions->addWidget(startButton_);
  runActions->addWidget(returnToLaunchButton_);
  runActions->addWidget(stopButton_);
  layout->addLayout(runActions);

  retryHoldButton_ = new QPushButton("Retry Hold", this);
  retryHoldButton_->setObjectName("retrySwarmHoldButton");
  connect(retryHoldButton_, &QPushButton::clicked, this,
          [this]() { emit retryHoldRequested(selectedGroupId()); });
  layout->addWidget(retryHoldButton_);
  for (auto* commandButton : {armButton_, takeoffButton_, landButton_, disarmButton_, startButton_,
                              returnToLaunchButton_, stopButton_, retryHoldButton_}) {
    commandButton->setMinimumHeight(theme::kCommandButtonMinHeight);
  }
  layout->addStretch();
  refreshSelectedGroup();
}

void SwarmPanel::setGroups(const std::vector<SwarmGroupView>& groups) {
  const QString previousId = selectedGroupId();
  groups_ = groups;
  const QSignalBlocker blocker(groupCombo_);
  int selectedIndex = -1;
  for (int index = 0; index < static_cast<int>(groups_.size()); ++index) {
    const QString name = QString::fromStdString(groups_[index].definition.name);
    const QString id = QString::fromStdString(groups_[index].definition.id);
    if (index < groupCombo_->count()) {
      groupCombo_->setItemText(index, name);
      groupCombo_->setItemData(index, id);
    } else {
      groupCombo_->addItem(name, id);
    }
    if (id == previousId) {
      selectedIndex = index;
    }
  }
  while (groupCombo_->count() > static_cast<int>(groups_.size())) {
    groupCombo_->removeItem(groupCombo_->count() - 1);
  }
  if (!groups_.empty()) {
    groupCombo_->setCurrentIndex(selectedIndex >= 0 ? selectedIndex : 0);
  }
  refreshSelectedGroup();
}

QString SwarmPanel::selectedGroupId() const {
  return groupCombo_ != nullptr ? groupCombo_->currentData().toString() : QString();
}

std::optional<double> SwarmPanel::commonRelativeAltitudeMeters() const {
  const int index = groupCombo_->currentIndex();
  if (index < 0 || index >= static_cast<int>(groups_.size()) ||
      groups_[index].definition.assetTypeId != "uav") {
    return std::nullopt;
  }
  return relativeAltitudeSpin_->value();
}

void SwarmPanel::refreshSelectedGroup() {
  const int index = groupCombo_->currentIndex();
  const bool hasGroup = index >= 0 && index < static_cast<int>(groups_.size());
  if (!hasGroup) {
    stateLabel_->setText("No swarm groups");
    destinationLabel_->setText("Destination: not set");
    statusLabel_->clear();
    errorLabel_->clear();
    memberList_->clear();
    altitudeRow_->setVisible(false);
    loadedGroupId_.clear();
    loadedSeparationMeters_.reset();
    loadedMaximumSpeedMetersPerSecond_.reset();
    loadedRelativeAltitudeMeters_.reset();
    updateButtons();
    return;
  }

  const auto& view = groups_[index];
  const QString groupId = QString::fromStdString(view.definition.id);
  const bool selectedGroupChanged = loadedGroupId_ != groupId;
  stateLabel_->setText(
      QString("State: %1").arg(QString::fromUtf8(domain::swarm::swarmRunStateName(view.state))));
  statusLabel_->setText(view.status);
  if (view.definition.destination.has_value()) {
    destinationLabel_->setText(QString("Destination: %1, %2")
                                   .arg(view.definition.destination->latitude, 0, 'f', 5)
                                   .arg(view.definition.destination->longitude, 0, 'f', 5));
  } else {
    destinationLabel_->setText("Destination: not set");
  }
  errorLabel_->setText(view.error);
  for (int row = 0; row < view.memberLabels.size(); ++row) {
    if (row < memberList_->count()) {
      memberList_->item(row)->setText(view.memberLabels.at(row));
    } else {
      memberList_->addItem(view.memberLabels.at(row));
    }
  }
  while (memberList_->count() > view.memberLabels.size()) {
    delete memberList_->takeItem(memberList_->count() - 1);
  }
  const auto loadSpinValue = [selectedGroupChanged](QDoubleSpinBox* spin, double storedValue,
                                                    std::optional<double>& loadedValue) {
    const bool storedValueChanged =
        !loadedValue.has_value() || std::abs(*loadedValue - storedValue) > 1e-9;
    QWidget* focusWidget = QApplication::focusWidget();
    const bool isBeingEdited =
        spin->hasFocus() || (focusWidget != nullptr && spin->isAncestorOf(focusWidget));
    if (selectedGroupChanged || (storedValueChanged && !isBeingEdited)) {
      const QSignalBlocker blocker(spin);
      spin->setValue(storedValue);
      loadedValue = storedValue;
    }
  };
  loadSpinValue(separationSpin_, view.definition.config.separationDistanceMeters,
                loadedSeparationMeters_);
  loadSpinValue(maximumSpeedSpin_, view.definition.config.maximumSpeedMetersPerSecond,
                loadedMaximumSpeedMetersPerSecond_);
  const bool isUav = view.definition.assetTypeId == "uav";
  altitudeRow_->setVisible(isUav);
  if (isUav) {
    loadSpinValue(relativeAltitudeSpin_,
                  view.definition.commonRelativeAltitudeMeters.value_or(
                      domain::swarm::kMinimumUavRelativeAltitudeMeters),
                  loadedRelativeAltitudeMeters_);
  }
  loadedGroupId_ = groupId;
  updateButtons();
}

void SwarmPanel::updateButtons() {
  const int index = groupCombo_->currentIndex();
  const bool hasGroup = index >= 0 && index < static_cast<int>(groups_.size());
  const auto state = hasGroup ? groups_[index].state : domain::swarm::SwarmRunState::Faulted;
  const bool active = hasGroup && domain::swarm::isActiveSwarmState(state);
  const bool rollbackActive = hasGroup && state == domain::swarm::SwarmRunState::Holding;
  const bool isUav = hasGroup && groups_[index].definition.assetTypeId == "uav";
  const bool canIssueStoppedCommand = hasGroup && !active &&
                                      (state == domain::swarm::SwarmRunState::Ready ||
                                       state == domain::swarm::SwarmRunState::Completed ||
                                       state == domain::swarm::SwarmRunState::Faulted);
  deleteButton_->setEnabled(hasGroup && !active);
  destinationButton_->setEnabled(hasGroup && !active);
  separationSpin_->setEnabled(hasGroup && !active);
  maximumSpeedSpin_->setEnabled(hasGroup && !active);
  relativeAltitudeSpin_->setEnabled(hasGroup && !active);
  startButton_->setEnabled(hasGroup && !active &&
                           groups_[index].definition.destination.has_value());
  armButton_->setEnabled(canIssueStoppedCommand);
  takeoffButton_->setVisible(isUav);
  takeoffButton_->setEnabled(isUav && canIssueStoppedCommand);
  landButton_->setVisible(isUav);
  landButton_->setEnabled(isUav && !rollbackActive &&
                          state != domain::swarm::SwarmRunState::Preparing);
  disarmButton_->setEnabled(canIssueStoppedCommand);
  returnToLaunchButton_->setEnabled(hasGroup && !rollbackActive);
  stopButton_->setEnabled(hasGroup && !rollbackActive);
  retryHoldButton_->setVisible(hasGroup && !groups_[index].error.isEmpty());
}

} // namespace e2c::ui::panels
