#include "ui/main_window/MainWindow.h"

#include "infrastructure/vehicle/QGrpcVehicleCommandApi.h"
#include "ui/dialogs/AddAssetDialog.h"
#include "ui/panels/AssetRosterPanel.h"
#include "ui/panels/MapWorkspacePanel.h"
#include "ui/panels/RightSidebar.h"
#include "ui/panels/VideoWorkspacePanel.h"
#include "ui/shell/StatusStripWidget.h"
#include "ui/shell/TopBarWidget.h"
#include "ui/theme/UiTokens.h"

#include <QFont>
#include <QLabel>
#include <QUuid>
#include <QStackedWidget>
#include <QSplitter>
#include <QTimer>
#include <QtGlobal>
#include <QVBoxLayout>
#include <QWidget>

namespace e2c::ui::main_window {

namespace {

bool assetLinksMatch(const models::AssetLink& lhs, const models::AssetLink& rhs) {
  if (!lhs.id.isEmpty() && !rhs.id.isEmpty()) {
    return lhs.id == rhs.id;
  }

  return lhs.callsign == rhs.callsign && lhs.assetTypeId == rhs.assetTypeId &&
         lhs.sysId == rhs.sysId && lhs.linkType == rhs.linkType && lhs.targetIp == rhs.targetIp &&
         lhs.port == rhs.port;
}

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent),
      vehicleCommandApi_(std::make_unique<infrastructure::vehicle::QGrpcVehicleCommandApi>()) {
  setWindowTitle("e2c");
  resize(1600, 920);
  setCentralWidget(buildCentralShell());
}

QWidget* MainWindow::buildCentralShell() {
  auto* root = new QWidget(this);

  auto* layout = new QVBoxLayout(root);
  layout->setContentsMargins(theme::kShellPadding, theme::kShellPadding, theme::kShellPadding,
                             theme::kShellPadding);
  layout->setSpacing(theme::kShellSpacing);
  topBar_ = new shell::TopBarWidget(root);
  connect(topBar_, &shell::TopBarWidget::currentViewChanged, this,
          &MainWindow::setCurrentWorkspaceView);
  layout->addWidget(topBar_);
  layout->addWidget(buildWorkspace(), 1);
  layout->addWidget(new shell::StatusStripWidget(root));

  telemetryRefreshTimer_ = new QTimer(root);
  telemetryRefreshTimer_->setInterval(500);
  connect(telemetryRefreshTimer_, &QTimer::timeout, this, &MainWindow::refreshTelemetryPanel);
  telemetryRefreshTimer_->start();

  return root;
}

QWidget* MainWindow::buildFlyWorkspace() {
  auto* flyWorkspace = new QSplitter(Qt::Horizontal, workspaceStack_);
  QWidget* primaryWorkspace = nullptr;

  if (qEnvironmentVariableIsSet("E2C_DISABLE_WEBENGINE_IN_TESTS")) {
    mapWorkspacePanel_ = nullptr;
    primaryWorkspace = buildPlaceholderWorkspace("Fly View", "Fly workspace placeholder.");
    primaryWorkspace->setParent(flyWorkspace);
  } else {
    mapWorkspacePanel_ = new panels::MapWorkspacePanel(flyWorkspace);
    primaryWorkspace = mapWorkspacePanel_;
  }

  rightSidebar_ = new panels::RightSidebar(flyWorkspace);

  flyWorkspace->setChildrenCollapsible(false);
  flyWorkspace->setHandleWidth(theme::kSplitterHandleWidth);
  flyWorkspace->addWidget(primaryWorkspace);
  flyWorkspace->addWidget(rightSidebar_);
  flyWorkspace->setStretchFactor(0, 1);
  flyWorkspace->setStretchFactor(1, 0);
  flyWorkspace->setCollapsible(0, false);
  flyWorkspace->setCollapsible(1, false);
  flyWorkspace->setSizes({900, 360});

  return flyWorkspace;
}

QWidget* MainWindow::buildPlaceholderWorkspace(const QString& title, const QString& description) {
  auto* placeholder = new QWidget(this);
  QString objectNameBase = title;
  objectNameBase.remove(' ');
  placeholder->setObjectName(QString("%1WorkspacePanel").arg(objectNameBase.toLower()));
  auto* layout = new QVBoxLayout(placeholder);
  layout->setContentsMargins(theme::kPanelPadding, theme::kPanelPadding, theme::kPanelPadding,
                             theme::kPanelPadding);
  layout->setSpacing(theme::kPanelSpacing);

  auto* titleLabel = new QLabel(title, placeholder);
  QFont titleFont = titleLabel->font();
  titleFont.setBold(true);
  if (titleFont.pointSizeF() > 0.0) {
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2.0);
  }
  titleLabel->setFont(titleFont);

  auto* descriptionLabel = new QLabel(description, placeholder);
  descriptionLabel->setWordWrap(true);

  layout->addWidget(titleLabel);
  layout->addWidget(descriptionLabel);
  layout->addStretch();

  return placeholder;
}

QWidget* MainWindow::buildWorkspace() {
  auto* workspaceSplitter = new QSplitter(Qt::Horizontal, this);
  assetPanel_ = new panels::AssetRosterPanel(workspaceSplitter);
  workspaceStack_ = new QStackedWidget(workspaceSplitter);
  workspaceStack_->setObjectName("workspaceStack");

  auto* flyWorkspace = buildFlyWorkspace();
  auto* videoWorkspace = new panels::VideoWorkspacePanel(workspaceStack_);
  auto* missionPlanningWorkspace =
      buildPlaceholderWorkspace("Mission Planning", "Mission planning workspace placeholder.");
  auto* replayWorkspace = buildPlaceholderWorkspace("Replay View", "Replay workspace placeholder.");

  workspaceStack_->addWidget(flyWorkspace);
  workspaceStack_->addWidget(videoWorkspace);
  workspaceStack_->addWidget(missionPlanningWorkspace);
  workspaceStack_->addWidget(replayWorkspace);

  workspacesById_.insert(QString::fromLatin1(shell::view_ids::kFlyView), flyWorkspace);
  workspacesById_.insert(QString::fromLatin1(shell::view_ids::kVideoView), videoWorkspace);
  workspacesById_.insert(QString::fromLatin1(shell::view_ids::kMissionPlanningView),
                         missionPlanningWorkspace);
  workspacesById_.insert(QString::fromLatin1(shell::view_ids::kReplayView), replayWorkspace);

  workspaceSplitter->setChildrenCollapsible(false);
  workspaceSplitter->setHandleWidth(theme::kSplitterHandleWidth);
  workspaceSplitter->addWidget(assetPanel_);
  workspaceSplitter->addWidget(workspaceStack_);
  workspaceSplitter->setStretchFactor(0, 0);
  workspaceSplitter->setStretchFactor(1, 1);
  workspaceSplitter->setCollapsible(0, false);
  workspaceSplitter->setCollapsible(1, false);
  workspaceSplitter->setSizes({300, 1260});

  connect(assetPanel_, &panels::AssetRosterPanel::addAssetRequested, this,
          &MainWindow::showAddAssetDialog);
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetChanged, rightSidebar_,
          &panels::RightSidebar::setSelectedAsset);
  if (mapWorkspacePanel_ != nullptr) {
    connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetChanged, mapWorkspacePanel_,
            &panels::MapWorkspacePanel::setSelectedAsset);
  }
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetCleared, rightSidebar_,
          &panels::RightSidebar::clearSelectedAsset);

  if (const auto selectedAsset = assetPanel_->selectedAsset(); selectedAsset.has_value()) {
    rightSidebar_->setSelectedAsset(*selectedAsset);
    if (mapWorkspacePanel_ != nullptr) {
      mapWorkspacePanel_->setSelectedAsset(*selectedAsset);
    }
  } else {
    rightSidebar_->clearSelectedAsset();
  }

  setCurrentWorkspaceView(QString::fromLatin1(shell::view_ids::kFlyView));

  return workspaceSplitter;
}

void MainWindow::setCurrentWorkspaceView(const QString& workspaceId) {
  if (workspaceStack_ == nullptr || !workspacesById_.contains(workspaceId)) {
    if (workspaceStack_ != nullptr) {
      const QWidget* flyWorkspace =
          workspacesById_.value(QString::fromLatin1(shell::view_ids::kFlyView), nullptr);
      if (flyWorkspace != nullptr) {
        workspaceStack_->setCurrentWidget(const_cast<QWidget*>(flyWorkspace));
      }
    }
    return;
  }

  workspaceStack_->setCurrentWidget(workspacesById_.value(workspaceId));
}

void MainWindow::showAddAssetDialog() {
  dialogs::AddAssetDialog dialog(vehicleCommandApi_.get(), this);
  if (dialog.exec() != QDialog::Accepted || assetPanel_ == nullptr) {
    return;
  }

  auto asset = dialog.assetLink();
  if (asset.id.isEmpty()) {
    asset.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  }
  assetPanel_->addAsset(asset);
  connectedAsset_ = asset;
  if (topBar_ != nullptr) {
    topBar_->setLinkStatus(QString("connected to %1").arg(asset.callsign));
  }
  refreshTelemetryPanel();
}

void MainWindow::refreshTelemetryPanel() {
  if (rightSidebar_ == nullptr || vehicleCommandApi_ == nullptr) {
    return;
  }

  if (assetPanel_ == nullptr) {
    rightSidebar_->clearTelemetry();
    return;
  }

  const auto telemetry = vehicleCommandApi_->latestTelemetry();
  if (!telemetry.has_value()) {
    if (connectedAsset_.has_value()) {
      connectedAsset_.reset();
      if (topBar_ != nullptr) {
        topBar_->setLinkStatus("disconnected");
      }
    }
    rightSidebar_->clearTelemetry();
    return;
  }

  if (mapWorkspacePanel_ != nullptr && telemetry->latitudeDeg.has_value() &&
      telemetry->longitudeDeg.has_value() && connectedAsset_.has_value()) {
    mapWorkspacePanel_->setAssetLocation(*connectedAsset_, *telemetry->latitudeDeg,
                                         *telemetry->longitudeDeg);
  }

  const auto selectedAsset = assetPanel_->selectedAsset();
  if (!selectedAsset.has_value() || !connectedAsset_.has_value() ||
      !assetLinksMatch(*selectedAsset, *connectedAsset_)) {
    rightSidebar_->clearTelemetry();
    return;
  }

  rightSidebar_->setTelemetry(*telemetry);
}

} // namespace e2c::ui::main_window
