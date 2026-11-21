#include "ui/panels/RightSidebar.h"

#include "ui/panels/ControlPanel.h"
#include "ui/panels/TelemetryPanel.h"
#include "ui/panels/SwarmPanel.h"
#include "ui/theme/UiTokens.h"

#include <QFrame>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

namespace e2c::ui::panels {

namespace {

// Lets a tab page scroll instead of forcing its full height (or width) onto the window.
QScrollArea* makeScrollablePage(QWidget* page, QWidget* parent) {
  auto* scrollArea = new QScrollArea(parent);
  scrollArea->setWidgetResizable(true);
  scrollArea->setFrameShape(QFrame::NoFrame);
  scrollArea->setWidget(page);
  return scrollArea;
}

} // namespace

RightSidebar::RightSidebar(QWidget* parent) : QWidget(parent) {
  setMinimumWidth(kMinimumWidth);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelCompactPadding, theme::kPanelCompactPadding,
                             theme::kPanelCompactPadding, theme::kPanelCompactPadding);
  layout->setSpacing(theme::kZeroSpacing);

  auto* tabs = new QTabWidget(this);
  controlPanel_ = new ControlPanel(tabs);
  connect(controlPanel_, &ControlPanel::controlActionRequested, this,
          &RightSidebar::controlActionRequested);
  connect(controlPanel_, &ControlPanel::modeChangeRequested, this,
          &RightSidebar::modeChangeRequested);
  telemetryPanel_ = new TelemetryPanel(tabs);
  connect(telemetryPanel_, &TelemetryPanel::configureVideoStreamRequested, this,
          &RightSidebar::configureVideoStreamRequested);
  tabs->addTab(makeScrollablePage(controlPanel_, tabs), "Control");
  tabs->addTab(telemetryPanel_, "Telemetry");
  swarmPanel_ = new SwarmPanel(tabs);
  tabs->addTab(makeScrollablePage(swarmPanel_, tabs), "Swarms");

  layout->addWidget(tabs);
}

void RightSidebar::clearSelectedAsset() {
  if (controlPanel_ != nullptr) {
    controlPanel_->clearSelectedAsset();
  }

  if (telemetryPanel_ != nullptr) {
    telemetryPanel_->clearSelectedAsset();
  }

  clearTelemetry();
}

void RightSidebar::setSelectedAsset(const models::AssetLink& asset) {
  if (controlPanel_ != nullptr) {
    controlPanel_->setSelectedAsset(asset);
  }

  if (telemetryPanel_ != nullptr) {
    telemetryPanel_->setSelectedAsset(asset);
  }
}

void RightSidebar::setIndividualCommandsEnabled(bool enabled, const QString& reason) {
  if (controlPanel_ != nullptr) {
    controlPanel_->setIndividualCommandsEnabled(enabled, reason);
  }
}

void RightSidebar::setMissionQueueEntries(const QStringList& entries,
                                          const QString& placeholderText) {
  if (controlPanel_ == nullptr) {
    return;
  }

  controlPanel_->setMissionQueueEntries(entries, placeholderText);
}

void RightSidebar::clearTelemetry() {
  if (telemetryPanel_ == nullptr) {
    return;
  }

  telemetryPanel_->clearTelemetry();
}

void RightSidebar::setTelemetry(const application::vehicle::TelemetrySnapshot& telemetry) {
  if (telemetryPanel_ == nullptr) {
    return;
  }

  telemetryPanel_->setTelemetry(telemetry);
}

SwarmPanel* RightSidebar::swarmPanel() const {
  return swarmPanel_;
}

} // namespace e2c::ui::panels
