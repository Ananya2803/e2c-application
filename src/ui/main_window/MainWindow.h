#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "ui/models/AssetLink.h"

#include <QHash>
#include <QMainWindow>
#include <QString>

#include <memory>
#include <optional>
#include <vector>

class QStackedWidget;
class QTimer;

namespace e2c::ui::panels {
class AssetRosterPanel;
class MapWorkspacePanel;
class MissionSidebar;
class RightSidebar;
} // namespace e2c::ui::panels

namespace e2c::ui::shell {
class TopBarWidget;
}

namespace e2c::ui::main_window {

class MainWindow : public QMainWindow {
public:
  explicit MainWindow(QWidget* parent = nullptr);

private:
  struct AssetConnection {
    models::AssetLink asset;
    std::unique_ptr<application::vehicle::VehicleCommandApi> api;
  };

  QWidget* buildCentralShell();
  QWidget* buildMapWorkspaceShell();
  QWidget* buildPlaceholderWorkspace(const QString& title, const QString& description);
  QWidget* buildWorkspace();
  void setCurrentWorkspaceView(const QString& workspaceId);
  void showAddAssetDialog();
  void handleControlAction(const QString& actionId, const models::AssetLink& asset);
  void handleModeChange(const QString& mode, const models::AssetLink& asset);
  void handleMapWaypointPlotted(double latitude, double longitude);
  void sendGotoLocation(const models::AssetLink& asset, double latitude, double longitude);
  void refreshTelemetryPanel();
  AssetConnection* findConnection(const models::AssetLink& asset);
  const AssetConnection* findConnection(const models::AssetLink& asset) const;
  void showCommandResult(const QString& commandLabel, const models::AssetLink& asset,
                         const application::vehicle::CommandResult& result);
  void updateLinkStatus();

  panels::AssetRosterPanel* assetPanel_ = nullptr;
  panels::MapWorkspacePanel* mapWorkspacePanel_ = nullptr;
  panels::MissionSidebar* missionSidebar_ = nullptr;
  panels::RightSidebar* rightSidebar_ = nullptr;
  shell::TopBarWidget* topBar_ = nullptr;
  QTimer* telemetryRefreshTimer_ = nullptr;
  QStackedWidget* mapSidebarStack_ = nullptr;
  QStackedWidget* workspaceStack_ = nullptr;
  QHash<QString, QWidget*> workspacesById_;
  std::vector<AssetConnection> assetConnections_;
  std::optional<models::AssetLink> pendingHomePointSelectionAsset_;
  std::optional<models::AssetLink> pendingGotoLocationSelectionAsset_;
  std::unique_ptr<application::vehicle::VehicleCommandApi> pendingConnectionApi_;
};

} // namespace e2c::ui::main_window
