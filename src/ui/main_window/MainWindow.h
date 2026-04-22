#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "domain/navigation/GeoPoint.h"
#include "ui/models/AssetLink.h"

#include <QHash>
#include <QMainWindow>
#include <QString>
#include <QVector>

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
class VideoWorkspacePanel;
} // namespace e2c::ui::panels

namespace e2c::ui::shell {
class StatusStripWidget;
class TopBarWidget;
} // namespace e2c::ui::shell

namespace e2c::ui::main_window {

class MainWindow : public QMainWindow {
public:
  explicit MainWindow(QWidget* parent = nullptr);

private:
  struct UploadedMissionState {
    QString title;
    QVector<domain::navigation::GeoPoint> waypoints;
    bool started = false;
  };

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
  void showAddExternalCameraDialog();
  void showConfigureVideoStreamDialog(const models::AssetLink& asset);
  void handleControlAction(const QString& actionId, const models::AssetLink& asset);
  void handleModeChange(const QString& mode, const models::AssetLink& asset);
  void removeAsset(const models::AssetLink& asset);
  void handleMapWaypointPlotted(double latitude, double longitude);
  void handleMapPlotModeChanged(bool enabled);
  void handleMissionUploadRequested();
  void sendGotoLocation(const models::AssetLink& asset, double latitude, double longitude);
  void syncMapInteractionState();
  void refreshMissionDraftOverlay();
  void refreshMissionQueuePanel();
  void refreshTelemetryPanel();
  bool hasAssetConnection(const models::AssetLink& asset) const;
  bool hasAssetConnection(const QString& assetId) const;
  AssetConnection* findConnection(const models::AssetLink& asset);
  const AssetConnection* findConnection(const models::AssetLink& asset) const;
  void showCommandResult(const QString& commandLabel, const models::AssetLink& asset,
                         const application::vehicle::CommandResult& result);
  void updateLinkStatus();

  panels::AssetRosterPanel* assetPanel_ = nullptr;
  panels::MapWorkspacePanel* mapWorkspacePanel_ = nullptr;
  panels::MissionSidebar* missionSidebar_ = nullptr;
  panels::RightSidebar* rightSidebar_ = nullptr;
  panels::VideoWorkspacePanel* videoWorkspacePanel_ = nullptr;
  shell::StatusStripWidget* statusStrip_ = nullptr;
  shell::TopBarWidget* topBar_ = nullptr;
  QTimer* telemetryRefreshTimer_ = nullptr;
  QStackedWidget* mapSidebarStack_ = nullptr;
  QStackedWidget* workspaceStack_ = nullptr;
  QHash<QString, QWidget*> workspacesById_;
  QHash<QString, UploadedMissionState> uploadedMissionStatesByAssetId_;
  QString currentWorkspaceId_;
  std::vector<AssetConnection> assetConnections_;
  std::optional<models::AssetLink> pendingHomePointSelectionAsset_;
  std::optional<models::AssetLink> pendingGotoLocationSelectionAsset_;
  bool manualMapPlotModeEnabled_ = false;
  std::unique_ptr<application::vehicle::VehicleCommandApi> pendingConnectionApi_;
};

} // namespace e2c::ui::main_window
