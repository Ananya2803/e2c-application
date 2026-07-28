#include "ui/panels/SwarmPanel.h"

#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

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

namespace e2c::ui::panels {

namespace {

QString runStateText(domain::swarm::SwarmRunState state) {
  switch (state) {
  case domain::swarm::SwarmRunState::Ready:
    return "Ready";
  case domain::swarm::SwarmRunState::Preparing:
    return "Preparing";
  case domain::swarm::SwarmRunState::Running:
    return "Running";
  case domain::swarm::SwarmRunState::Holding:
    return "Holding";
  case domain::swarm::SwarmRunState::Completed:
    return "Completed";
  case domain::swarm::SwarmRunState::Faulted:
    return "Faulted";
  }
  return "Unknown";
}

bool activeState(domain::swarm::SwarmRunState state) {
  return state == domain::swarm::SwarmRunState::Preparing ||
         state == domain::swarm::SwarmRunState::Running ||
         state == domain::swarm::SwarmRunState::Holding;
}

} // namespace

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
  destinationLabel_ = new QLabel("Destination: not set", summaryBox);
  destinationLabel_->setWordWrap(true);
  errorLabel_ = new QLabel(summaryBox);
  errorLabel_->setObjectName("swarmErrorLabel");
  errorLabel_->setWordWrap(true);
  errorLabel_->setStyleSheet("color: #ef4444;");
  summaryLayout->addWidget(stateLabel_);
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
  altitudeMslSpin_ = new QDoubleSpinBox(altitudeRow_);
  altitudeMslSpin_->setObjectName("swarmAltitudeMslSpin");
  altitudeMslSpin_->setRange(-400.0, 10000.0);
  altitudeMslSpin_->setSuffix(" m MSL");
  altitudeMslSpin_->setDecimals(1);
  altitudeLayout->addWidget(altitudeMslSpin_);
  form->addRow("Common altitude", altitudeRow_);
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
  connect(destinationButton_, &QPushButton::clicked, this,
          [this]() { emit setDestinationRequested(selectedGroupId(), commonAltitudeMslMeters()); });
  layout->addWidget(destinationButton_);

  auto* runActions = new QHBoxLayout;
  startButton_ = new QPushButton("Start", this);
  startButton_->setObjectName("startSwarmButton");
  stopButton_ = new QPushButton("Stop / Hold", this);
  stopButton_->setObjectName("stopSwarmButton");
  connect(startButton_, &QPushButton::clicked, this, [this]() {
    emit startRequested(selectedGroupId(), separationSpin_->value(), maximumSpeedSpin_->value(),
                        commonAltitudeMslMeters());
  });
  connect(stopButton_, &QPushButton::clicked, this,
          [this]() { emit stopRequested(selectedGroupId()); });
  runActions->addWidget(startButton_);
  runActions->addWidget(stopButton_);
  layout->addLayout(runActions);

  retryHoldButton_ = new QPushButton("Retry Hold", this);
  retryHoldButton_->setObjectName("retrySwarmHoldButton");
  connect(retryHoldButton_, &QPushButton::clicked, this,
          [this]() { emit retryHoldRequested(selectedGroupId()); });
  layout->addWidget(retryHoldButton_);
  layout->addStretch();
  refreshSelectedGroup();
}

void SwarmPanel::setGroups(const std::vector<SwarmGroupView>& groups) {
  const QString previousId = selectedGroupId();
  groups_ = groups;
  const QSignalBlocker blocker(groupCombo_);
  groupCombo_->clear();
  int selectedIndex = -1;
  for (int index = 0; index < static_cast<int>(groups_.size()); ++index) {
    groupCombo_->addItem(groups_[index].definition.name, groups_[index].definition.id);
    if (groups_[index].definition.id == previousId) {
      selectedIndex = index;
    }
  }
  if (!groups_.empty()) {
    groupCombo_->setCurrentIndex(selectedIndex >= 0 ? selectedIndex : 0);
  }
  refreshSelectedGroup();
}

QString SwarmPanel::selectedGroupId() const {
  return groupCombo_ != nullptr ? groupCombo_->currentData().toString() : QString();
}

std::optional<double> SwarmPanel::commonAltitudeMslMeters() const {
  const int index = groupCombo_->currentIndex();
  if (index < 0 || index >= static_cast<int>(groups_.size()) ||
      groups_[index].definition.assetTypeId != "uav") {
    return std::nullopt;
  }
  return altitudeMslSpin_->value();
}

void SwarmPanel::refreshSelectedGroup() {
  const int index = groupCombo_->currentIndex();
  const bool hasGroup = index >= 0 && index < static_cast<int>(groups_.size());
  if (!hasGroup) {
    stateLabel_->setText("No swarm groups");
    destinationLabel_->setText("Destination: not set");
    errorLabel_->clear();
    memberList_->clear();
    altitudeRow_->setVisible(false);
    updateButtons();
    return;
  }

  const auto& view = groups_[index];
  stateLabel_->setText(QString("State: %1").arg(runStateText(view.state)));
  if (view.definition.destination.has_value()) {
    destinationLabel_->setText(QString("Destination: %1, %2")
                                   .arg(view.definition.destination->latitude, 0, 'f', 5)
                                   .arg(view.definition.destination->longitude, 0, 'f', 5));
  } else {
    destinationLabel_->setText("Destination: not set");
  }
  errorLabel_->setText(view.error);
  memberList_->clear();
  memberList_->addItems(view.memberLabels);
  separationSpin_->setValue(view.definition.config.separationDistanceMeters);
  maximumSpeedSpin_->setValue(view.definition.config.maximumSpeedMetersPerSecond);
  const bool isUav = view.definition.assetTypeId == "uav";
  altitudeRow_->setVisible(isUav);
  if (isUav && view.definition.commonAltitudeMslMeters.has_value()) {
    altitudeMslSpin_->setValue(*view.definition.commonAltitudeMslMeters);
  } else if (isUav) {
    altitudeMslSpin_->setValue(0.0);
  }
  updateButtons();
}

void SwarmPanel::updateButtons() {
  const int index = groupCombo_->currentIndex();
  const bool hasGroup = index >= 0 && index < static_cast<int>(groups_.size());
  const auto state = hasGroup ? groups_[index].state : domain::swarm::SwarmRunState::Faulted;
  const bool active = hasGroup && activeState(state);
  deleteButton_->setEnabled(hasGroup && !active);
  destinationButton_->setEnabled(hasGroup && !active);
  separationSpin_->setEnabled(hasGroup && !active);
  maximumSpeedSpin_->setEnabled(hasGroup && !active);
  altitudeMslSpin_->setEnabled(hasGroup && !active);
  startButton_->setEnabled(hasGroup && !active &&
                           groups_[index].definition.destination.has_value());
  stopButton_->setEnabled(active);
  retryHoldButton_->setVisible(hasGroup && state == domain::swarm::SwarmRunState::Faulted);
}

} // namespace e2c::ui::panels
