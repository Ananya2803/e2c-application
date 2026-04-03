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
#include <QMessageBox>
#include <QProgressDialog>
#include <QUuid>
#include <QPointer>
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

QString grpcEndpointForAsset(const models::AssetLink& asset) {
  return QString("http://%1:%2").arg(asset.targetIp).arg(asset.port);
}

QString linkStatusText(int connectedCount, const std::optional<models::AssetLink>& selectedAsset,
                       const std::optional<models::AssetLink>& connectedSelectedAsset) {
  if (connectedCount <= 0) {
    return "disconnected";
  }

  if (connectedSelectedAsset.has_value()) {
    return QString("connected to %1 (%2 total)")
        .arg(connectedSelectedAsset->callsign)
        .arg(connectedCount);
  }

  if (selectedAsset.has_value()) {
    if (connectedCount == 1) {
      return "1 link connected";
    }

    return QString("%1 links connected").arg(connectedCount);
  }

  if (connectedCount == 1) {
    return "1 link connected";
  }

  return QString("%1 links connected").arg(connectedCount);
}

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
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
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetChanged, this,
          [this](const models::AssetLink&) { refreshTelemetryPanel(); });
  if (mapWorkspacePanel_ != nullptr) {
    connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetChanged, mapWorkspacePanel_,
            &panels::MapWorkspacePanel::setSelectedAsset);
  }
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetCleared, rightSidebar_,
          &panels::RightSidebar::clearSelectedAsset);
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetCleared, this,
          [this]() { refreshTelemetryPanel(); });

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
  if (pendingConnectionApi_ != nullptr) {
    QMessageBox::information(this, "Connection In Progress",
                             "Wait for the current vehicle connection to finish first.");
    return;
  }

  dialogs::AddAssetDialog dialog(nullptr, this);
  if (dialog.exec() != QDialog::Accepted || assetPanel_ == nullptr) {
    return;
  }

  auto asset = dialog.assetLink();
  if (asset.id.isEmpty()) {
    asset.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  }

  if (asset.linkType == "TCP") {
    auto* progressDialog = new QProgressDialog(QString("Connecting to %1...").arg(asset.callsign),
                                               QString(), 0, 0, this);
    progressDialog->setWindowTitle("Connecting");
    progressDialog->setWindowModality(Qt::WindowModal);
    progressDialog->setCancelButton(nullptr);
    progressDialog->setMinimumDuration(0);
    progressDialog->setAutoClose(false);
    progressDialog->setAutoReset(false);
    progressDialog->show();

    auto* vehicleCommandApi = new infrastructure::vehicle::QGrpcVehicleCommandApi();
    pendingConnectionApi_.reset(vehicleCommandApi);

    QPointer<QProgressDialog> progressDialogGuard(progressDialog);
    vehicleCommandApi->connectAsync(
        grpcEndpointForAsset(asset).toStdString(), this,
        [this, asset, progressDialogGuard](application::vehicle::CommandResult connectionResult) {
          if (progressDialogGuard != nullptr) {
            progressDialogGuard->close();
            progressDialogGuard->deleteLater();
          }

          auto vehicleCommandApi = std::move(pendingConnectionApi_);
          if (!connectionResult.accepted) {
            QMessageBox::warning(this, "Connection Failed",
                                 QString::fromStdString(connectionResult.message));
            return;
          }

          if (assetPanel_ == nullptr) {
            return;
          }

          assetPanel_->addAsset(asset);
          assetConnections_.push_back({asset, std::move(vehicleCommandApi)});
          updateLinkStatus();
          refreshTelemetryPanel();
        });
    return;
  }

  assetPanel_->addAsset(asset);
  assetConnections_.push_back({asset, nullptr});
  updateLinkStatus();
  refreshTelemetryPanel();
}

void MainWindow::refreshTelemetryPanel() {
  if (rightSidebar_ == nullptr) {
    return;
  }

  if (assetPanel_ == nullptr) {
    rightSidebar_->clearTelemetry();
    return;
  }

  if (mapWorkspacePanel_ != nullptr) {
    for (const auto& assetConnection : assetConnections_) {
      if (assetConnection.api == nullptr) {
        continue;
      }

      const auto telemetry = assetConnection.api->latestTelemetry();
      if (!telemetry.has_value() || !telemetry->latitudeDeg.has_value() ||
          !telemetry->longitudeDeg.has_value()) {
        continue;
      }

      mapWorkspacePanel_->setAssetLocation(assetConnection.asset, *telemetry->latitudeDeg,
                                           *telemetry->longitudeDeg);
    }
  }

  const auto selectedAsset = assetPanel_->selectedAsset();
  const AssetConnection* selectedConnection =
      selectedAsset.has_value() ? findConnection(*selectedAsset) : nullptr;
  if (selectedConnection == nullptr || selectedConnection->api == nullptr) {
    updateLinkStatus();
    rightSidebar_->clearTelemetry();
    return;
  }

  const auto telemetry = selectedConnection->api->latestTelemetry();
  if (!telemetry.has_value()) {
    updateLinkStatus();
    rightSidebar_->clearTelemetry();
    return;
  }

  updateLinkStatus();
  rightSidebar_->setTelemetry(*telemetry);
}

MainWindow::AssetConnection* MainWindow::findConnection(const models::AssetLink& asset) {
  for (auto& assetConnection : assetConnections_) {
    if (assetLinksMatch(assetConnection.asset, asset)) {
      return &assetConnection;
    }
  }

  return nullptr;
}

const MainWindow::AssetConnection*
MainWindow::findConnection(const models::AssetLink& asset) const {
  for (const auto& assetConnection : assetConnections_) {
    if (assetLinksMatch(assetConnection.asset, asset)) {
      return &assetConnection;
    }
  }

  return nullptr;
}

void MainWindow::updateLinkStatus() {
  if (topBar_ == nullptr) {
    return;
  }

  int connectedCount = 0;
  for (const auto& assetConnection : assetConnections_) {
    if (assetConnection.api != nullptr && assetConnection.api->isConnected()) {
      ++connectedCount;
    }
  }

  const std::optional<models::AssetLink> selectedAsset =
      assetPanel_ != nullptr ? assetPanel_->selectedAsset() : std::optional<models::AssetLink>{};
  std::optional<models::AssetLink> connectedSelectedAsset;
  if (selectedAsset.has_value()) {
    if (const auto* selectedConnection = findConnection(*selectedAsset);
        selectedConnection != nullptr && selectedConnection->api != nullptr &&
        selectedConnection->api->isConnected()) {
      connectedSelectedAsset = selectedConnection->asset;
    }
  }

  topBar_->setLinkStatus(linkStatusText(connectedCount, selectedAsset, connectedSelectedAsset));
}

} // namespace e2c::ui::main_window
