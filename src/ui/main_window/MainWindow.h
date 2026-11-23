#pragma once

#include "application/fleet/FleetService.h"
#include "application/platform/PlatformRuntimeApi.h"
#include "application/vehicle/VehicleCommandApi.h"
#include "domain/navigation/GeoPoint.h"
#include "ui/models/AssetLink.h"

#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <QString>
#include <QVector>

#include <memory>
#include <optional>
#include <vector>

class QDockWidget;
class QItemSelectionModel;
class QProgressDialog;
class QCloseEvent;
class QSoundEffect;
class QShowEvent;
class QSplitter;
class QStackedWidget;
class QTimer;

namespace e2c::application::voice {
class SpeechTranscriber;
class VoiceCommandController;
class VoiceCommandDispatcher;
class VoiceSettings;
class VoiceToolRegistry;
} // namespace e2c::application::voice

namespace e2c::application::swarm {
class SwarmController;
} // namespace e2c::application::swarm

namespace e2c::infrastructure::voice {
class MicrophoneCapture;
class OllamaChatClient;
} // namespace e2c::infrastructure::voice

namespace e2c::ui::models {
class FleetListModel;
} // namespace e2c::ui::models

namespace e2c::ui::panels {
class AssetRosterPanel;
class MapWorkspacePanel;
class MissionSidebar;
class RightSidebar;
class VideoWorkspacePanel;
class VoiceAssistantPanel;
} // namespace e2c::ui::panels

namespace e2c::ui::voice {
class MainWindowAssetDirectory;
class VoicePttFilter;
} // namespace e2c::ui::voice

namespace e2c::ui::shell {
class StatusStripWidget;
class TopBarWidget;
} // namespace e2c::ui::shell

namespace e2c::ui::main_window {

class MainWindow : public QMainWindow {
public:
  explicit MainWindow(QWidget* parent = nullptr);
  ~MainWindow() override;

protected:
  void closeEvent(QCloseEvent* event) override;
  void showEvent(QShowEvent* event) override;

private:
  void applyInitialGeometry();
  void applyDefaultPanelWidths();

  struct UploadedMissionState {
    QString title;
    QVector<domain::navigation::GeoPoint> waypoints;
    bool started = false;
  };

  using AssetConnection = application::fleet::FleetAsset;

  enum class MapSelectionKind {
    None,
    Home,
    Goto,
    SwarmDestination,
  };

  struct PendingMapSelection {
    MapSelectionKind kind = MapSelectionKind::None;
    std::optional<models::AssetLink> asset;
    QString swarmGroupId;
    std::optional<double> swarmRelativeAltitudeMeters;
    bool restoreMissionPlotMode = false;
  };

  QWidget* buildCentralShell();
  QWidget* buildMapWorkspaceShell();
  QWidget* buildPlaceholderWorkspace(const QString& title, const QString& description);
  QWidget* buildWorkspace();
  void setCurrentWorkspaceView(const QString& workspaceId);
  void showAddAssetDialog();
  // Starts connecting `asset` through FleetService; the asset joins the fleet once connected.
  void connectAsset(const models::AssetLink& asset, const QString& endpoint,
                    std::optional<application::platform::PlatformRuntimeHandle> runtime,
                    QPointer<QProgressDialog> progressDialog);
  bool ensurePlatformRuntime();
  QString resolveOrchestratorRoot(bool allowPrompt);
  bool stopManagedPlatforms(int timeoutMilliseconds);
  void showAddExternalCameraDialog();
  void showConfigureVideoStreamDialog(const models::AssetLink& asset);
  void handleControlAction(const QString& actionId, const models::AssetLink& asset);
  void handleModeChange(const QString& mode, const models::AssetLink& asset);
  void removeAsset(const models::AssetLink& asset);
  void handleMapWaypointPlotted(double latitude, double longitude);
  void handleMapPlotModeChanged(bool enabled);
  void handleMissionUploadRequested();
  void sendGotoLocation(const models::AssetLink& asset, double latitude, double longitude);
  void armMapSelection(PendingMapSelection selection);
  void clearPendingMapSelection(bool restoreMissionPlotMode = true);
  void syncMapInteractionState();
  // Mission draft overlay and mission queue, in that order.
  void refreshMissionViews();
  // Everything that shows per-asset state: the mission views, then the telemetry panel. Call it
  // after the selected asset, a connection or an asset's uploaded mission changes.
  void refreshAssetStateViews();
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
  void setupVoiceAssistant();
  void setupViewMenu();
  void setupSwarmControls();
  void showCreateSwarmDialog();
  void refreshSwarmPanel();
  void refreshIndividualCommandLock();
  bool allowIndividualCommand(const models::AssetLink& asset, const QString& commandLabel);
  bool confirmStopSwarmForAsset(const models::AssetLink& asset);
  bool waitForSwarmToStop(const QString& groupId, int timeoutMilliseconds);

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
  QSplitter* workspaceSplitter_ = nullptr;
  QSplitter* mapWorkspaceSplitter_ = nullptr;
  bool defaultPanelWidthsApplied_ = false;
  QHash<QString, QWidget*> workspacesById_;
  QHash<QString, UploadedMissionState> uploadedMissionStatesByAssetId_;
  QString currentWorkspaceId_;
  std::unique_ptr<application::fleet::FleetService> fleetService_;
  models::FleetListModel* fleetModel_ = nullptr;
  QItemSelectionModel* fleetSelection_ = nullptr;
  PendingMapSelection pendingMapSelection_;
  bool manualMapPlotModeEnabled_ = false;
  std::unique_ptr<application::platform::PlatformRuntimeApi> platformRuntime_;
  std::unique_ptr<application::swarm::SwarmController> swarmController_;

  panels::VoiceAssistantPanel* voicePanel_ = nullptr;
  QDockWidget* voiceDock_ = nullptr;
  std::unique_ptr<application::voice::VoiceSettings> voiceSettings_;
  std::unique_ptr<application::voice::VoiceToolRegistry> voiceToolRegistry_;
  std::unique_ptr<voice::MainWindowAssetDirectory> voiceAssetDirectory_;
  std::unique_ptr<application::voice::VoiceCommandDispatcher> voiceDispatcher_;
  std::unique_ptr<application::voice::SpeechTranscriber> speechTranscriber_;
  std::unique_ptr<infrastructure::voice::OllamaChatClient> ollamaClient_;
  std::unique_ptr<application::voice::VoiceCommandController> voiceController_;
  std::unique_ptr<infrastructure::voice::MicrophoneCapture> microphoneCapture_;
  voice::VoicePttFilter* voicePttFilter_ = nullptr;
  QSoundEffect* voiceCapturePlayer_ = nullptr;
  QString lastVoiceCaptureWavPath_;
};

} // namespace e2c::ui::main_window
