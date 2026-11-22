#include "ui/main_window/MainWindow.h"

#include "application/voice/SpeechTranscriber.h"
#include "application/voice/VoiceCommandController.h"
#include "application/voice/VoiceCommandDispatcher.h"
#include "application/voice/VoiceSettings.h"
#include "application/voice/VoiceToolCatalog.h"
#include "application/voice/VoiceToolRegistry.h"
#include "application/swarm/SwarmController.h"
#include "application/vehicle/TelemetryNavigation.h"
#include "infrastructure/platform/DockerPlatformRuntime.h"
#include "infrastructure/vehicle/QGrpcVehicleCommandApi.h"
#include "infrastructure/voice/MicrophoneCapture.h"
#include "infrastructure/voice/OllamaChatClient.h"
#ifdef E2C_HAS_WHISPER
#include "infrastructure/voice/WhisperTranscriber.h"
#endif
#include "ui/dialogs/AddAssetDialog.h"
#include "ui/dialogs/VoiceSettingsDialog.h"
#include "ui/dialogs/CreateSwarmDialog.h"
#include "ui/helpers/GotoTargetSelection.h"
#include "ui/main_window/InitialWindowGeometry.h"
#include "ui/models/VehicleControlProfile.h"
#include "ui/panels/AssetRosterPanel.h"
#include "ui/panels/VoiceAssistantPanel.h"
#include "ui/panels/SwarmPanel.h"
#include "ui/voice/MainWindowAssetDirectory.h"
#include "ui/voice/VoicePttFilter.h"
#include "ui/panels/MapWorkspacePanel.h"
#include "ui/panels/MissionSidebar.h"
#include "ui/panels/RightSidebar.h"
#include "ui/panels/VideoWorkspacePanel.h"
#include "ui/shell/StatusStripWidget.h"
#include "ui/shell/TopBarWidget.h"
#include "ui/theme/UiTokens.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QDockWidget>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QSoundEffect>
#include <QStandardPaths>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QSet>
#include <QSettings>
#include <QShowEvent>
#include <QProgressDialog>
#include <QPushButton>
#include <QScreen>
#include <QUuid>
#include <QPointer>
#include <QStackedWidget>
#include <QSplitter>
#include <QTimer>
#include <QtGlobal>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <variant>

namespace e2c::ui::main_window {

namespace {

constexpr int kMissionStartStepTimeoutMs = 15000;

struct MissionStartOperationState {
  QPointer<QProgressDialog> progressDialog;
  QPointer<QTimer> timeoutTimer;
  QString stepDescription;
  bool cancelled = false;
  bool finished = false;
};

const models::AssetLink* assetUsingNetworkEndpoint(const std::vector<models::AssetLink>& assets,
                                                   const models::AssetLink& endpoint) {
  const auto endpointKey = models::networkEndpointKey(endpoint);
  const auto asset = std::find_if(assets.cbegin(), assets.cend(),
                                  [&endpointKey](const models::AssetLink& candidate) {
                                    return models::requiresTargetEndpoint(candidate.linkType) &&
                                           models::networkEndpointKey(candidate) == endpointKey;
                                  });
  return asset != assets.cend() ? &*asset : nullptr;
}

const models::AssetLink* assetUsingSysId(const std::vector<models::AssetLink>& assets, int sysId) {
  const auto asset =
      std::find_if(assets.cbegin(), assets.cend(), [sysId](const models::AssetLink& candidate) {
        return candidate.sysId == sysId;
      });
  return asset != assets.cend() ? &*asset : nullptr;
}

QSet<QString> voiceActionIdsForAssetType(const QString& assetTypeId) {
  QSet<QString> actionIds;
  const auto& profile = models::vehicleControlProfileForAssetType(assetTypeId);
  for (const auto* group :
       {&profile.masterArm, &profile.missionQueue, &profile.tactical, &profile.homePoint}) {
    for (const auto& action : group->actions) {
      actionIds.insert(action.id);
    }
  }
  return actionIds;
}

// Used when the build has no whisper.cpp (see E2C_HAS_WHISPER); keeps the typed-command path
// fully functional without speech-to-text.
class UnavailableSpeechTranscriber : public application::voice::SpeechTranscriber {
public:
  void
  transcribeAsync(std::vector<float>, QObject*,
                  std::function<void(application::voice::TranscriptionResult)> callback) override {
    callback({false, {}, "Speech recognition is not available in this build."});
  }
  void cancel() override {}
  bool isReady() const override {
    return false;
  }
};

bool isSrtUrl(const QString& value) {
  return value.trimmed().startsWith("srt://", Qt::CaseInsensitive);
}

QString controlActionLabel(const QString& actionId) {
  static const QHash<QString, QString> kActionLabels = {
      {"armSystem", "Arm System"},
      {"safe", "Safe"},
      {"pauseMission", "Pause"},
      {"resumeMission", "Resume"},
      {"startMission", "Start Mission"},
      {"clearQueue", "Clear Queue"},
      {"setHere", "Set Here"},
      {"onMap", "On Map"},
      {"homeRtl", "RTL"},
      {"takeoff", "Takeoff"},
      {"land", "Land"},
      {"loiter", "Loiter"},
      {"rtl", "RTL"},
      {"startPatrol", "Start Patrol"},
      {"holdStation", "Hold Station"},
      {"gotoLocation", "Goto Location"},
      {"intercept", "Intercept"},
      {"rtb", "RTB"},
      {"surface", "Surface"},
      {"diveToDepth", "Dive To Depth"},
      {"pingSonar", "Ping Sonar"},
      {"abortDive", "Abort Dive"},
  };

  const auto actionLabelIt = kActionLabels.constFind(actionId);
  return actionLabelIt == kActionLabels.cend() ? actionId : actionLabelIt.value();
}

application::vehicle::CommandResult unsupportedCommandResult(const QString& commandLabel) {
  return {false, QString("%1 is not supported by the current vehicle command API.")
                     .arg(commandLabel)
                     .toStdString()};
}

std::optional<domain::navigation::GeoPoint>
missionStartAnchorFromTelemetry(const application::vehicle::TelemetrySnapshot& telemetry) {
  if (!telemetry.latitudeDeg.has_value() || !telemetry.longitudeDeg.has_value()) {
    return std::nullopt;
  }

  if (!std::isfinite(*telemetry.latitudeDeg) || !std::isfinite(*telemetry.longitudeDeg)) {
    return std::nullopt;
  }

  if (*telemetry.latitudeDeg < -90.0 || *telemetry.latitudeDeg > 90.0 ||
      *telemetry.longitudeDeg < -180.0 || *telemetry.longitudeDeg > 180.0) {
    return std::nullopt;
  }

  const auto altitudeMeters = application::vehicle::relativeAltitudeMeters(telemetry);
  if (!altitudeMeters.has_value() || !std::isfinite(*altitudeMeters)) {
    return std::nullopt;
  }

  return domain::navigation::GeoPoint{*telemetry.latitudeDeg, *telemetry.longitudeDeg,
                                      *altitudeMeters};
}

bool isLoiterFlightMode(const application::vehicle::TelemetrySnapshot& telemetry) {
  if (!telemetry.flightMode.has_value()) {
    return false;
  }

  const QString mode = QString::fromStdString(*telemetry.flightMode).trimmed().toLower();
  return mode == "loiter" || mode == "hold" || mode == "hold station" || mode == "station keep";
}

bool shouldAutoTakeoffBeforeMissionStart(const application::vehicle::TelemetrySnapshot& telemetry) {
  if (telemetry.armed.has_value() && !*telemetry.armed) {
    return true;
  }

  if (telemetry.relativeAltitudeMeters.has_value() &&
      std::isfinite(*telemetry.relativeAltitudeMeters)) {
    return *telemetry.relativeAltitudeMeters < 1.0;
  }

  return false;
}

bool isUavAsset(const models::AssetLink& asset) {
  return asset.assetTypeId == "uav";
}

double minimumGotoAltitudeMeters(const models::AssetLink& asset) {
  return isUavAsset(asset) ? 1.0 : 0.0;
}

std::optional<double> lowAltitudeConfirmationThresholdMeters(const models::AssetLink& asset) {
  if (isUavAsset(asset)) {
    return 5.0;
  }

  return std::nullopt;
}

std::optional<domain::navigation::GeoPoint>
vehiclePositionFromTelemetry(const application::vehicle::VehicleCommandApi& api) {
  const auto telemetry = api.latestTelemetry();
  if (!telemetry.has_value() || !telemetry->latitudeDeg.has_value() ||
      !telemetry->longitudeDeg.has_value()) {
    return std::nullopt;
  }

  if (!std::isfinite(*telemetry->latitudeDeg) || !std::isfinite(*telemetry->longitudeDeg)) {
    return std::nullopt;
  }

  const auto altitudeMeters = application::vehicle::mslAltitudeMeters(*telemetry);
  if (!altitudeMeters.has_value()) {
    return std::nullopt;
  }

  return domain::navigation::GeoPoint{*telemetry->latitudeDeg, *telemetry->longitudeDeg,
                                      *altitudeMeters};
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

std::uint32_t missionCommandForWaypoint(const panels::MissionDraftWaypoint& waypoint) {
  // TODO: Extend this mapping when the mission editor supports more MAV_CMD values.
  if (waypoint.commandId == "waypoint") {
    return domain::mission::kMavCmdNavWaypoint;
  }

  return domain::mission::kMavCmdNavWaypoint;
}

using MissionBuildResult = std::variant<std::vector<domain::mission::MissionItem>, QString>;

MissionBuildResult
buildMissionItemsForDraft(const panels::MissionSidebarDraft& missionDraft,
                          const std::optional<domain::navigation::GeoPoint>& startAnchor) {
  const std::size_t startAnchorOffset = startAnchor.has_value() ? 1U : 0U;
  const std::size_t missionItemCount =
      static_cast<std::size_t>(missionDraft.waypoints.size()) + startAnchorOffset;
  constexpr auto kMaxMissionSequence = std::numeric_limits<std::uint16_t>::max();
  if (missionItemCount > kMaxMissionSequence) {
    return QString("mission exceeds MAVLink sequence limit of %1 items")
        .arg(static_cast<qulonglong>(kMaxMissionSequence));
  }

  std::vector<domain::mission::MissionItem> missionItems;
  missionItems.reserve(static_cast<std::size_t>(missionItemCount));

  if (startAnchor.has_value()) {
    domain::mission::MissionItem anchorItem;
    anchorItem.sequence = 0U;
    anchorItem.frame = domain::mission::kMavFrameGlobalRelativeAlt;
    anchorItem.command = domain::mission::kMavCmdNavWaypoint;
    anchorItem.current = true;
    anchorItem.autoContinue = true;
    anchorItem.param1 = 0.0F;
    anchorItem.param2 = 0.0F;
    anchorItem.param3 = 0.0F;
    anchorItem.param4 = 0.0F;
    anchorItem.latitudeDegE7 = static_cast<std::int32_t>(std::llround(startAnchor->latitude * 1e7));
    anchorItem.longitudeDegE7 =
        static_cast<std::int32_t>(std::llround(startAnchor->longitude * 1e7));
    anchorItem.altitudeMeters = static_cast<float>(startAnchor->altitudeMeters);
    anchorItem.missionType = domain::mission::kMavMissionTypeStandard;
    missionItems.push_back(anchorItem);
  }

  for (int index = 0; index < missionDraft.waypoints.size(); ++index) {
    const auto& waypoint = missionDraft.waypoints.at(index);
    const std::size_t intendedSequence = static_cast<std::size_t>(index) + startAnchorOffset;
    if (intendedSequence > kMaxMissionSequence) {
      return QString("waypoint %1 exceeds MAVLink sequence limit of %2")
          .arg(index + 1)
          .arg(static_cast<qulonglong>(kMaxMissionSequence));
    }

    domain::mission::MissionItem missionItem;
    missionItem.sequence = static_cast<std::uint16_t>(intendedSequence);
    missionItem.frame = domain::mission::kMavFrameGlobalRelativeAlt;
    missionItem.command = missionCommandForWaypoint(waypoint);
    missionItem.current = !startAnchor.has_value() && index == 0;
    missionItem.autoContinue = true;
    missionItem.param1 = static_cast<float>(waypoint.holdTimeSeconds);
    missionItem.param2 = static_cast<float>(waypoint.acceptanceRadiusMeters);
    missionItem.param3 = 0.0F;
    missionItem.param4 = 0.0F;
    missionItem.latitudeDegE7 =
        static_cast<std::int32_t>(std::llround(waypoint.location.latitude * 1e7));
    missionItem.longitudeDegE7 =
        static_cast<std::int32_t>(std::llround(waypoint.location.longitude * 1e7));
    missionItem.altitudeMeters = static_cast<float>(waypoint.altitudeMeters);
    missionItem.missionType = domain::mission::kMavMissionTypeStandard;
    missionItems.push_back(missionItem);
  }

  return missionItems;
}

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent), currentWorkspaceId_(QString::fromLatin1(shell::view_ids::kFlyView)) {
  setWindowTitle("e2c");
  setCentralWidget(buildCentralShell());
  setupVoiceAssistant();
  applyInitialGeometry();
}

void MainWindow::showEvent(QShowEvent* event) {
  QMainWindow::showEvent(event);
  if (!defaultPanelWidthsApplied_) {
    defaultPanelWidthsApplied_ = true;
    applyDefaultPanelWidths();
  }
}

void MainWindow::applyDefaultPanelWidths() {
  // Splitter sizes set before the window has its real width get rescaled proportionally, which
  // would shrink the side panels, so give them their default widths once the window is laid out.
  // The map takes whatever is left; on a narrow window QSplitter clamps to the minimum widths.
  constexpr int kDefaultAssetRosterWidth = 300;
  constexpr int kDefaultMapSidebarWidth = 360;

  if (workspaceSplitter_ != nullptr) {
    const int available = workspaceSplitter_->width() - workspaceSplitter_->handleWidth();
    workspaceSplitter_->setSizes(
        {kDefaultAssetRosterWidth, std::max(0, available - kDefaultAssetRosterWidth)});
  }
  if (mapWorkspaceSplitter_ != nullptr) {
    const int available = mapWorkspaceSplitter_->width() - mapWorkspaceSplitter_->handleWidth();
    mapWorkspaceSplitter_->setSizes(
        {std::max(0, available - kDefaultMapSidebarWidth), kDefaultMapSidebarWidth});
  }
}

void MainWindow::applyInitialGeometry() {
  // Preferred size on screens with room for it; smaller screens open maximised instead.
  constexpr QSize kPreferredClientSize(1600, 920);
  // Room for the title bar and borders, whose real size is only known once the window is shown.
  constexpr QSize kFrameAllowance(16, 40);

  const QScreen* targetScreen = screen();
  const QRect availableGeometry =
      targetScreen != nullptr ? targetScreen->availableGeometry() : QRect();
  const auto placement =
      initialWindowPlacement(availableGeometry, kPreferredClientSize, kFrameAllowance);

  resize(placement.clientSize);
  if (availableGeometry.isValid() && !availableGeometry.isEmpty()) {
    move(placement.framePosition);
  }
  if (placement.maximized) {
    setWindowState(windowState() | Qt::WindowMaximized);
  }
}

MainWindow::~MainWindow() = default;

void MainWindow::closeEvent(QCloseEvent* event) {
  bool hasActiveSwarm = false;
  if (swarmController_ != nullptr) {
    for (const auto& group : swarmController_->groups()) {
      const auto state = swarmController_->state(QString::fromStdString(group.id));
      if (domain::swarm::isActiveSwarmState(state)) {
        hasActiveSwarm = true;
        break;
      }
    }
  }
  if (hasActiveSwarm &&
      QMessageBox::question(this, "Stop Active Swarms",
                            "Stop and command Hold for all active swarm groups before exiting?",
                            QMessageBox::Yes | QMessageBox::Cancel,
                            QMessageBox::Cancel) != QMessageBox::Yes) {
    event->ignore();
    return;
  }
  if (swarmController_ != nullptr) {
    swarmController_->stopAll();
    if (!waitForSwarmToStop({}, 3000) &&
        QMessageBox::warning(
            this, "Swarm Hold Unresolved",
            "One or more swarm groups are still active or have not acknowledged Hold. Exit anyway?",
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) {
      event->ignore();
      return;
    }
  }
  if (!stopManagedPlatforms(5000) &&
      QMessageBox::warning(this, "Managed Platform Cleanup",
                           "One or more UI-managed platform servers could not be stopped. "
                           "Exit anyway?",
                           QMessageBox::Yes | QMessageBox::Cancel,
                           QMessageBox::Cancel) != QMessageBox::Yes) {
    event->ignore();
    return;
  }
  QMainWindow::closeEvent(event);
}

void MainWindow::setupVoiceAssistant() {
  using application::voice::VoiceCommandController;

  voiceSettings_ = std::make_unique<application::voice::VoiceSettings>();
  voiceToolRegistry_ = std::make_unique<application::voice::VoiceToolRegistry>();
  application::voice::registerVehicleTools(*voiceToolRegistry_);

  voiceAssetDirectory_ = std::make_unique<voice::MainWindowAssetDirectory>(
      [this]() {
        std::vector<application::voice::VoiceAssetInfo> infos;
        const auto selected = assetPanel_ != nullptr ? assetPanel_->selectedAsset() : std::nullopt;
        for (const auto& connection : assetConnections_) {
          application::voice::VoiceAssetInfo info;
          info.assetId = connection.asset.id;
          info.callsign = connection.asset.callsign;
          info.assetTypeId = connection.asset.assetTypeId;
          info.isSelected = selected.has_value() && selected->id == connection.asset.id;
          info.isConnected = connection.api != nullptr && connection.api->isConnected();
          info.supportedActionIds = voiceActionIdsForAssetType(connection.asset.assetTypeId);
          if (swarmController_ != nullptr &&
              swarmController_->isAssetControlled(connection.asset.id)) {
            info.supportedActionIds = {"get_vehicle_status"};
          }
          if (connection.api != nullptr) {
            info.telemetry = connection.api->latestTelemetry();
          }
          infos.push_back(std::move(info));
        }
        return infos;
      },
      [this](const QString& callsign) -> application::vehicle::VehicleCommandApi* {
        for (auto& connection : assetConnections_) {
          if (connection.asset.callsign == callsign) {
            return connection.api.get();
          }
        }
        return nullptr;
      });

  voiceDispatcher_ = std::make_unique<application::voice::VoiceCommandDispatcher>(
      *voiceToolRegistry_, *voiceAssetDirectory_);
#ifdef E2C_HAS_WHISPER
  speechTranscriber_ = std::make_unique<infrastructure::voice::WhisperTranscriber>(
      voiceSettings_->resolvedWhisperModelPath());
#else
  speechTranscriber_ = std::make_unique<UnavailableSpeechTranscriber>();
#endif
  ollamaClient_ = std::make_unique<infrastructure::voice::OllamaChatClient>(*voiceSettings_);
  voiceController_ = std::make_unique<VoiceCommandController>(
      *speechTranscriber_, *ollamaClient_, *voiceDispatcher_, *voiceAssetDirectory_,
      *voiceToolRegistry_);
  voiceController_->setConfirmationTimeoutSeconds(voiceSettings_->confirmTimeoutSeconds());

  voicePanel_ = new panels::VoiceAssistantPanel();
  voiceDock_ = new QDockWidget("Voice Assistant", this);
  voiceDock_->setObjectName("voiceAssistantDock");
  voiceDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
  voiceDock_->setWidget(voicePanel_);
  addDockWidget(Qt::RightDockWidgetArea, voiceDock_);

  connect(voicePanel_, &panels::VoiceAssistantPanel::textCommandSubmitted, voiceController_.get(),
          &VoiceCommandController::submitTextCommand);
  connect(voicePanel_, &panels::VoiceAssistantPanel::confirmRequested, voiceController_.get(),
          &VoiceCommandController::confirmToolCall);
  connect(voicePanel_, &panels::VoiceAssistantPanel::rejectRequested, voiceController_.get(),
          &VoiceCommandController::rejectToolCall);

  connect(voiceController_.get(), &VoiceCommandController::transcriptReady, voicePanel_,
          &panels::VoiceAssistantPanel::appendOperatorUtterance);
  connect(voiceController_.get(), &VoiceCommandController::assistantMessage, voicePanel_,
          &panels::VoiceAssistantPanel::appendAssistantMessage);
  connect(voiceController_.get(), &VoiceCommandController::toolExecuted, voicePanel_,
          &panels::VoiceAssistantPanel::appendToolStatus);
  connect(voiceController_.get(), &VoiceCommandController::confirmationRequired, voicePanel_,
          &panels::VoiceAssistantPanel::showConfirmation);
  connect(voiceController_.get(), &VoiceCommandController::confirmationClosed, voicePanel_,
          &panels::VoiceAssistantPanel::resolveConfirmation);
  connect(voiceController_.get(), &VoiceCommandController::sessionFailed, voicePanel_,
          &panels::VoiceAssistantPanel::appendError);
  connect(voiceController_.get(), &VoiceCommandController::stateChanged, voicePanel_,
          &panels::VoiceAssistantPanel::setSessionState);
  connect(voiceController_.get(), &VoiceCommandController::commandAccepted, this, [this]() {
    refreshTelemetryPanel();
    refreshMissionQueuePanel();
  });

  // Push-to-talk: global hotkey and the top-bar mic button share start/finish handlers.
  microphoneCapture_ = std::make_unique<infrastructure::voice::MicrophoneCapture>();
  lastVoiceCaptureWavPath_ = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                                 .filePath("e2c-last-voice-capture.wav");
  voiceCapturePlayer_ = new QSoundEffect(this);
  connect(voicePanel_, &panels::VoiceAssistantPanel::playbackRequested, this, [this]() {
    voiceCapturePlayer_->stop();
    // Re-setting the source forces QSoundEffect to reload the overwritten file.
    voiceCapturePlayer_->setSource(QUrl());
    voiceCapturePlayer_->setSource(QUrl::fromLocalFile(lastVoiceCaptureWavPath_));
    voiceCapturePlayer_->play();
  });
  voicePttFilter_ = new voice::VoicePttFilter(this);
  voicePttFilter_->setHotkey(voiceSettings_->hotkey());
  qApp->installEventFilter(voicePttFilter_);
  if (topBar_ != nullptr) {
    topBar_->setVoiceHotkeyName(voiceSettings_->hotkey());
    connect(voiceController_.get(), &VoiceCommandController::stateChanged, topBar_,
            &shell::TopBarWidget::setVoiceState);
  }

  const auto startPushToTalk = [this]() {
    if (voiceController_->isBusy()) {
      return;
    }
    // Bias whisper towards the command vocabulary and the connected callsigns; this is the
    // main lever for recognizing accented speech over a fixed command set.
    QStringList callsigns;
    for (const auto& connection : assetConnections_) {
      callsigns << connection.asset.callsign;
    }
    speechTranscriber_->setInitialPrompt(
        QString("Ground control station voice commands. Vehicles: %1. Commands: arm, disarm, "
                "take off to twenty meters, land, return home, hold position, go to location, "
                "start mission, pause mission, resume mission, vehicle status.")
            .arg(callsigns.isEmpty() ? QString("none") : callsigns.join(", ")));
    voiceDock_->show();
    voiceController_->beginPttSession();
    microphoneCapture_->start(voiceSettings_->inputDeviceId());
  };
  const auto finishPushToTalk = [this]() {
    if (voiceController_->state() != application::voice::VoiceSessionState::Recording) {
      return;
    }
    // Keep capturing briefly after release so the tail of the last word isn't clipped.
    QTimer::singleShot(300, this, [this]() {
      if (voiceController_->state() != application::voice::VoiceSessionState::Recording) {
        return;
      }
      std::vector<float> pcm = microphoneCapture_->stop();
      // Persist the raw capture (even a silence-gated one) so the panel's playback button
      // lets the operator hear exactly what the microphone picked up.
      if (!microphoneCapture_->lastCapture().empty() &&
          infrastructure::voice::MicrophoneCapture::writeWavFile(
              lastVoiceCaptureWavPath_, microphoneCapture_->lastCapture())) {
        voicePanel_->setPlaybackAvailable(true);
      }
      if (pcm.empty()) {
        voicePanel_->appendError(
            "No speech detected — check the microphone selection and input level.");
        voiceController_->cancelSession();
        return;
      }
      voiceController_->finishPttSession(std::move(pcm));
    });
  };

  connect(voicePttFilter_, &voice::VoicePttFilter::pttPressed, this, startPushToTalk);
  connect(voicePttFilter_, &voice::VoicePttFilter::pttReleased, this, finishPushToTalk);
  if (topBar_ != nullptr) {
    connect(topBar_, &shell::TopBarWidget::micPressed, this, startPushToTalk);
    connect(topBar_, &shell::TopBarWidget::micReleased, this, finishPushToTalk);
  }
  connect(microphoneCapture_.get(), &infrastructure::voice::MicrophoneCapture::captureFailed, this,
          [this](const QString& reason) {
            voicePanel_->appendError(reason);
            voiceController_->cancelSession();
          });

  connect(voicePanel_, &panels::VoiceAssistantPanel::settingsRequested, this, [this]() {
    const auto fetchModels = [this](const QString& baseUrl, QObject* context, auto callback) {
      ollamaClient_->listModels(baseUrl, context, std::move(callback));
    };
    dialogs::VoiceSettingsDialog dialog(*voiceSettings_, fetchModels, this);
    if (dialog.exec() != QDialog::Accepted) {
      return;
    }
    voicePttFilter_->setHotkey(voiceSettings_->hotkey());
    voiceController_->setConfirmationTimeoutSeconds(voiceSettings_->confirmTimeoutSeconds());
    if (topBar_ != nullptr) {
      topBar_->setVoiceHotkeyName(voiceSettings_->hotkey());
    }
    // Ollama URL/model and mic device are read per request; whisper model changes need an
    // app restart because the loaded model stays resident.
  });
}

void MainWindow::setupSwarmControls() {
  if (rightSidebar_ == nullptr || rightSidebar_->swarmPanel() == nullptr) {
    return;
  }

  swarmController_ = std::make_unique<application::swarm::SwarmController>(
      [this](const QString& assetId) -> std::optional<application::swarm::SwarmAssetHandle> {
        for (auto& connection : assetConnections_) {
          if (connection.asset.id == assetId) {
            return application::swarm::SwarmAssetHandle{
                connection.asset.id, connection.asset.callsign, connection.asset.assetTypeId,
                connection.api.get()};
          }
        }
        return std::nullopt;
      },
      this);

  auto* panel = rightSidebar_->swarmPanel();
  const auto confirmGroupCommand = [this](const domain::swarm::SwarmDefinition& group,
                                          const QString& title, const QString& action,
                                          const QString& detail = QString()) {
    QStringList memberNames;
    for (const auto& assetId : group.memberAssetIds) {
      const QString assetIdString = QString::fromStdString(assetId);
      const auto connection = std::find_if(assetConnections_.cbegin(), assetConnections_.cend(),
                                           [&assetIdString](const AssetConnection& value) {
                                             return value.asset.id == assetIdString;
                                           });
      memberNames.append(connection != assetConnections_.cend() ? connection->asset.callsign
                                                                : assetIdString);
    }
    QString summary = QString("%1 %2?\n\nMembers: %3")
                          .arg(action, QString::fromStdString(group.name), memberNames.join(", "));
    if (!detail.isEmpty()) {
      summary += "\n\n" + detail;
    }
    return QMessageBox::question(this, title, summary, QMessageBox::Yes | QMessageBox::Cancel,
                                 QMessageBox::Cancel) == QMessageBox::Yes;
  };
  connect(panel, &panels::SwarmPanel::createRequested, this, &MainWindow::showCreateSwarmDialog);
  connect(panel, &panels::SwarmPanel::deleteRequested, this, [this](const QString& groupId) {
    QString error;
    if (!swarmController_->deleteGroup(groupId, &error)) {
      QMessageBox::warning(this, "Delete Swarm Group", error);
      return;
    }
    if (pendingMapSelection_.kind == MapSelectionKind::SwarmDestination &&
        pendingMapSelection_.swarmGroupId == groupId) {
      clearPendingMapSelection();
    }
    if (mapWorkspacePanel_ != nullptr) {
      mapWorkspacePanel_->clearSwarmDestination(groupId);
    }
    refreshSwarmPanel();
  });
  connect(panel, &panels::SwarmPanel::setDestinationRequested, this,
          [this](const QString& groupId, std::optional<double> relativeAltitudeMeters) {
            const auto group = swarmController_->group(groupId);
            if (!group.has_value() || mapWorkspacePanel_ == nullptr) {
              return;
            }
            PendingMapSelection selection;
            selection.kind = MapSelectionKind::SwarmDestination;
            selection.swarmGroupId = groupId;
            selection.swarmRelativeAltitudeMeters = relativeAltitudeMeters;
            armMapSelection(std::move(selection));
            manualMapPlotModeEnabled_ = false;
            syncMapInteractionState();
            QMessageBox::information(this, "Select Swarm Destination",
                                     QString("Click a destination on the map for %1.\n\n"
                                             "The swarm will place its centroid at this point, "
                                             "with members distributed around it.")
                                         .arg(QString::fromStdString(group->name)));
          });
  connect(panel, &panels::SwarmPanel::startRequested, this,
          [this, confirmGroupCommand](const QString& groupId, double separationMeters,
                                      double maximumSpeed,
                                      std::optional<double> relativeAltitudeMeters) {
            QString error;
            auto group = swarmController_->group(groupId);
            if (!group.has_value() || !group->destination.has_value()) {
              QMessageBox::warning(this, "Start Swarm",
                                   "Set a map destination before starting the swarm.");
              return;
            }
            QString detail = QString("Swarm-centroid destination: %1, %2\n"
                                     "Members will remain distributed around this point.\n"
                                     "Separation: %3 m\nMaximum speed: %4 m/s")
                                 .arg(group->destination->latitude, 0, 'f', 5)
                                 .arg(group->destination->longitude, 0, 'f', 5)
                                 .arg(separationMeters, 0, 'f', 1)
                                 .arg(maximumSpeed, 0, 'f', 1);
            if (group->assetTypeId == "uav" && relativeAltitudeMeters.has_value()) {
              detail += QString("\nAltitude above each home: %1 m\n\n"
                                "The GCS will automatically arm and take off members as needed.")
                            .arg(*relativeAltitudeMeters, 0, 'f', 1);
            } else {
              detail += "\n\nThe GCS will automatically arm members as needed.";
            }
            if (!confirmGroupCommand(*group, "Confirm Swarm Start", "Start", detail)) {
              return;
            }
            if (!swarmController_->configureAndStart(groupId, separationMeters, maximumSpeed,
                                                     *group->destination, relativeAltitudeMeters,
                                                     &error)) {
              QMessageBox::warning(this, "Start Swarm", error);
            }
          });
  connect(panel, &panels::SwarmPanel::armRequested, this,
          [this, confirmGroupCommand](const QString& groupId) {
            const auto group = swarmController_->group(groupId);
            if (!group.has_value() || !confirmGroupCommand(*group, "Confirm Swarm Arm", "Arm")) {
              return;
            }
            QString error;
            if (!swarmController_->arm(groupId, &error)) {
              QMessageBox::warning(this, "Swarm Arm", error);
            }
          });
  connect(panel, &panels::SwarmPanel::takeoffRequested, this,
          [this, confirmGroupCommand](const QString& groupId, double relativeAltitudeMeters) {
            const auto group = swarmController_->group(groupId);
            if (!group.has_value() ||
                !confirmGroupCommand(
                    *group, "Confirm Swarm Takeoff", "Take off",
                    QString("Target altitude: %1 m above each vehicle's home\n"
                            "Unarmed members will be armed automatically. Once all members reach "
                            "altitude, the swarm will Hold without navigating or landing.")
                        .arg(relativeAltitudeMeters, 0, 'f', 1))) {
              return;
            }
            QString error;
            if (!swarmController_->takeoff(groupId, relativeAltitudeMeters, &error)) {
              QMessageBox::warning(this, "Swarm Takeoff", error);
            }
          });
  connect(panel, &panels::SwarmPanel::landRequested, this,
          [this, confirmGroupCommand](const QString& groupId) {
            const auto group = swarmController_->group(groupId);
            if (!group.has_value() ||
                !confirmGroupCommand(
                    *group, "Confirm Swarm Land", "Land",
                    "Boids or RTL guidance will stop before Land mode is sent to every member.")) {
              return;
            }
            QString error;
            if (!swarmController_->land(groupId, &error)) {
              QMessageBox::warning(this, "Swarm Land", error);
            }
          });
  connect(panel, &panels::SwarmPanel::disarmRequested, this,
          [this, confirmGroupCommand](const QString& groupId) {
            const auto group = swarmController_->group(groupId);
            if (!group.has_value() ||
                !confirmGroupCommand(*group, "Confirm Swarm Disarm", "Disarm",
                                     "UAV members must already be safely landed.")) {
              return;
            }
            QString error;
            if (!swarmController_->disarm(groupId, &error)) {
              QMessageBox::warning(this, "Swarm Disarm", error);
            }
          });
  connect(panel, &panels::SwarmPanel::returnToLaunchRequested, this,
          [this, confirmGroupCommand](const QString& groupId) {
            const auto group = swarmController_->group(groupId);
            if (!group.has_value()) {
              return;
            }
            const QString actionName = group->assetTypeId == "usv" ? "Return to Base" : "RTL";
            if (!confirmGroupCommand(
                    *group, "Confirm Swarm RTL", QString("Command %1 for").arg(actionName),
                    "Boids target generation will stop immediately. The group remains controlled "
                    "while every member returns home; Hold Swarm and Land remain available.")) {
              return;
            }
            QString error;
            if (!swarmController_->returnToLaunch(groupId, &error)) {
              QMessageBox::warning(this, "Swarm RTL", error);
            }
          });
  connect(panel, &panels::SwarmPanel::stopRequested, this, [this](const QString& groupId) {
    swarmController_->stop(groupId, "Stopped by operator.");
  });
  connect(panel, &panels::SwarmPanel::retryHoldRequested, this,
          [this](const QString& groupId) { swarmController_->retryHold(groupId); });
  connect(swarmController_.get(), &application::swarm::SwarmController::groupsChanged, this,
          [this]() {
            refreshSwarmPanel();
            refreshIndividualCommandLock();
          });
  connect(swarmController_.get(), &application::swarm::SwarmController::groupChanged, this,
          [this](const QString&) {
            refreshSwarmPanel();
            refreshIndividualCommandLock();
          });
  if (assetPanel_ != nullptr) {
    connect(assetPanel_, &panels::AssetRosterPanel::assetCountChanged, this,
            [this](int) { refreshSwarmPanel(); });
  }
  refreshSwarmPanel();
  refreshIndividualCommandLock();
}

void MainWindow::showCreateSwarmDialog() {
  if (assetPanel_ == nullptr || swarmController_ == nullptr) {
    return;
  }
  std::vector<models::AssetLink> eligibleAssets;
  for (const auto& connection : assetConnections_) {
    if (connection.api != nullptr && connection.api->isConnected() &&
        (connection.asset.assetTypeId == "uav" || connection.asset.assetTypeId == "usv") &&
        swarmController_->activeGroupForAsset(connection.asset.id).isEmpty()) {
      eligibleAssets.push_back(connection.asset);
    }
  }
  if (eligibleAssets.size() < 3) {
    QMessageBox::information(this, "Create Swarm Group",
                             "At least three unassigned, connected UAVs or USVs are required.");
    return;
  }

  dialogs::CreateSwarmDialog dialog(std::move(eligibleAssets), this);
  if (dialog.exec() != QDialog::Accepted) {
    return;
  }
  auto definition = dialog.definition();
  if (definition.assetTypeId == "uav") {
    definition.commonRelativeAltitudeMeters = domain::swarm::kMinimumUavRelativeAltitudeMeters;
  }
  QString error;
  if (!swarmController_->createGroup(definition, &error)) {
    QMessageBox::warning(this, "Create Swarm Group", error);
  }
}

void MainWindow::refreshSwarmPanel() {
  if (swarmController_ == nullptr || rightSidebar_ == nullptr ||
      rightSidebar_->swarmPanel() == nullptr) {
    return;
  }
  QHash<QString, const AssetConnection*> connectionsByAssetId;
  connectionsByAssetId.reserve(static_cast<qsizetype>(assetConnections_.size()));
  for (const auto& connection : assetConnections_) {
    connectionsByAssetId.insert(connection.asset.id, &connection);
  }
  std::vector<panels::SwarmGroupView> views;
  for (const auto& group : swarmController_->groups()) {
    panels::SwarmGroupView view;
    view.definition = group;
    const QString groupId = QString::fromStdString(group.id);
    view.state = swarmController_->state(groupId);
    view.status = swarmController_->statusMessage(groupId);
    view.error = swarmController_->lastError(groupId);
    for (const auto& assetId : group.memberAssetIds) {
      const QString assetIdString = QString::fromStdString(assetId);
      const auto* connection = connectionsByAssetId.value(assetIdString, nullptr);
      const bool connected =
          connection != nullptr && connection->api != nullptr && connection->api->isConnected();
      view.memberLabels.append(
          QString("%1 — %2").arg(connection != nullptr ? connection->asset.callsign : assetIdString,
                                 connected ? "connected" : "offline"));
    }
    views.push_back(std::move(view));
  }
  rightSidebar_->swarmPanel()->setGroups(views);
}

void MainWindow::refreshIndividualCommandLock() {
  if (rightSidebar_ == nullptr || assetPanel_ == nullptr) {
    return;
  }
  const auto selectedAsset = assetPanel_->selectedAsset();
  if (!selectedAsset.has_value() || swarmController_ == nullptr ||
      !swarmController_->isAssetControlled(selectedAsset->id)) {
    rightSidebar_->setIndividualCommandsEnabled(true);
    return;
  }

  const QString groupId = swarmController_->activeGroupForAsset(selectedAsset->id);
  const auto group = swarmController_->group(groupId);
  const QString groupName = group.has_value() ? QString::fromStdString(group->name) : groupId;
  rightSidebar_->setIndividualCommandsEnabled(
      false, QString("Individual commands are locked while this vehicle is assigned to swarm "
                     "group “%1”. Use the Swarms tab for group commands.")
                 .arg(groupName));

  if (pendingMapSelection_.asset.has_value() &&
      pendingMapSelection_.asset->id == selectedAsset->id) {
    clearPendingMapSelection();
    syncMapInteractionState();
  }
}

bool MainWindow::allowIndividualCommand(const models::AssetLink& asset,
                                        const QString& commandLabel) {
  if (swarmController_ == nullptr || !swarmController_->isAssetControlled(asset.id)) {
    return true;
  }
  const QString groupId = swarmController_->activeGroupForAsset(asset.id);
  const auto group = swarmController_->group(groupId);
  const QString groupName = group.has_value() ? QString::fromStdString(group->name) : groupId;
  showCommandResult(
      commandLabel, asset,
      {false,
       QString("%1 is assigned to swarm group %2. The individual command was blocked; use the "
               "Swarms tab for group commands.")
           .arg(asset.callsign, groupName)
           .toStdString()});
  return false;
}

bool MainWindow::confirmStopSwarmForAsset(const models::AssetLink& asset) {
  if (swarmController_ == nullptr || !swarmController_->isAssetControlled(asset.id)) {
    return true;
  }
  const QString groupId = swarmController_->activeGroupForAsset(asset.id);
  const auto group = swarmController_->group(groupId);
  if (QMessageBox::question(
          this, "Stop Swarm Group",
          QString("%1 is controlled by swarm %2. Stop and hold the swarm before continuing?")
              .arg(asset.callsign,
                   group.has_value() ? QString::fromStdString(group->name) : groupId),
          QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) {
    return false;
  }
  swarmController_->stop(groupId, "Stopped for an individual asset command.");
  if (waitForSwarmToStop(groupId, 3000)) {
    return true;
  }
  QMessageBox::warning(
      this, "Swarm Hold Pending",
      "The swarm has not acknowledged Hold yet. The individual action was not sent.");
  return false;
}

bool MainWindow::waitForSwarmToStop(const QString& groupId, int timeoutMilliseconds) {
  if (swarmController_ == nullptr) {
    return true;
  }
  const auto isStopped = [this, &groupId]() {
    const auto groupIsActive = [this](const QString& id) {
      const auto state = swarmController_->state(id);
      return domain::swarm::isActiveSwarmState(state);
    };
    if (!groupId.isEmpty()) {
      return !groupIsActive(groupId);
    }
    const auto groups = swarmController_->groups();
    return std::none_of(groups.cbegin(), groups.cend(), [&groupIsActive](const auto& group) {
      return groupIsActive(QString::fromStdString(group.id));
    });
  };
  if (isStopped()) {
    return true;
  }

  QEventLoop loop;
  QTimer timeout;
  timeout.setSingleShot(true);
  connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
  connect(swarmController_.get(), &application::swarm::SwarmController::groupChanged, &loop,
          [&loop, &isStopped](const QString&) {
            if (isStopped()) {
              loop.quit();
            }
          });
  connect(swarmController_.get(), &application::swarm::SwarmController::groupsChanged, &loop,
          [&loop, &isStopped]() {
            if (isStopped()) {
              loop.quit();
            }
          });
  timeout.start(timeoutMilliseconds);
  loop.exec(QEventLoop::ExcludeUserInputEvents);
  return isStopped();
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
  statusStrip_ = new shell::StatusStripWidget(root);
  if (assetPanel_ != nullptr) {
    connect(assetPanel_, &panels::AssetRosterPanel::assetCountChanged, statusStrip_,
            &shell::StatusStripWidget::setAssetCount);
    statusStrip_->setAssetCount(static_cast<int>(assetPanel_->assets().size()));
  }
  layout->addWidget(statusStrip_);
  updateLinkStatus();

  telemetryRefreshTimer_ = new QTimer(root);
  telemetryRefreshTimer_->setInterval(500);
  connect(telemetryRefreshTimer_, &QTimer::timeout, this, &MainWindow::refreshTelemetryPanel);
  telemetryRefreshTimer_->start();

  return root;
}

QWidget* MainWindow::buildMapWorkspaceShell() {
  auto* mapWorkspaceShell = new QSplitter(Qt::Horizontal, workspaceStack_);
  QWidget* primaryWorkspace = nullptr;

  if (qEnvironmentVariableIsSet("E2C_DISABLE_WEBENGINE_IN_TESTS")) {
    mapWorkspacePanel_ = nullptr;
    primaryWorkspace = buildPlaceholderWorkspace("Fly View", "Fly workspace placeholder.");
    primaryWorkspace->setParent(mapWorkspaceShell);
    // Stand in for the map's width so the window keeps the same minimum size in tests.
    primaryWorkspace->setMinimumWidth(panels::MapWorkspacePanel::kMinimumWidth);
  } else {
    mapWorkspacePanel_ = new panels::MapWorkspacePanel(mapWorkspaceShell);
    primaryWorkspace = mapWorkspacePanel_;
  }

  mapSidebarStack_ = new QStackedWidget(mapWorkspaceShell);
  mapSidebarStack_->setObjectName("mapSidebarStack");
  rightSidebar_ = new panels::RightSidebar(mapSidebarStack_);
  missionSidebar_ = new panels::MissionSidebar(mapSidebarStack_);
  missionSidebar_->setMissionTemplates({});
  mapSidebarStack_->addWidget(rightSidebar_);
  mapSidebarStack_->addWidget(missionSidebar_);
  mapSidebarStack_->setCurrentWidget(rightSidebar_);

  mapWorkspaceShell->setChildrenCollapsible(false);
  mapWorkspaceShell->setHandleWidth(theme::kSplitterHandleWidth);
  mapWorkspaceShell->addWidget(primaryWorkspace);
  mapWorkspaceShell->addWidget(mapSidebarStack_);
  mapWorkspaceShell->setStretchFactor(0, 1);
  mapWorkspaceShell->setStretchFactor(1, 0);
  mapWorkspaceShell->setCollapsible(0, false);
  mapWorkspaceShell->setCollapsible(1, false);
  mapWorkspaceSplitter_ = mapWorkspaceShell;

  return mapWorkspaceShell;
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
  assetPanel_->setAssets({});
  workspaceStack_ = new QStackedWidget(workspaceSplitter);
  workspaceStack_->setObjectName("workspaceStack");

  auto* mapWorkspaceShell = buildMapWorkspaceShell();
  videoWorkspacePanel_ = new panels::VideoWorkspacePanel(workspaceStack_);
  auto* replayWorkspace = buildPlaceholderWorkspace("Replay View", "Replay workspace placeholder.");

  workspaceStack_->addWidget(mapWorkspaceShell);
  workspaceStack_->addWidget(videoWorkspacePanel_);
  workspaceStack_->addWidget(replayWorkspace);

  workspacesById_.insert(QString::fromLatin1(shell::view_ids::kFlyView), mapWorkspaceShell);
  workspacesById_.insert(QString::fromLatin1(shell::view_ids::kVideoView), videoWorkspacePanel_);
  workspacesById_.insert(QString::fromLatin1(shell::view_ids::kMissionPlanningView),
                         mapWorkspaceShell);
  workspacesById_.insert(QString::fromLatin1(shell::view_ids::kReplayView), replayWorkspace);

  workspaceSplitter->setChildrenCollapsible(false);
  workspaceSplitter->setHandleWidth(theme::kSplitterHandleWidth);
  workspaceSplitter->addWidget(assetPanel_);
  workspaceSplitter->addWidget(workspaceStack_);
  workspaceSplitter->setStretchFactor(0, 0);
  workspaceSplitter->setStretchFactor(1, 1);
  workspaceSplitter->setCollapsible(0, false);
  workspaceSplitter->setCollapsible(1, false);
  workspaceSplitter_ = workspaceSplitter;

  connect(assetPanel_, &panels::AssetRosterPanel::addAssetRequested, this,
          &MainWindow::showAddAssetDialog);
  connect(assetPanel_, &panels::AssetRosterPanel::removeAssetRequested, this,
          &MainWindow::removeAsset);
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetChanged, rightSidebar_,
          &panels::RightSidebar::setSelectedAsset);
  if (mapWorkspacePanel_ != nullptr) {
    connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetChanged, mapWorkspacePanel_,
            &panels::MapWorkspacePanel::setSelectedAsset);
  }
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetChanged, this,
          [this](const models::AssetLink&) {
            clearPendingMapSelection();
            syncMapInteractionState();
            refreshMissionDraftOverlay();
            refreshMissionQueuePanel();
            refreshTelemetryPanel();
            refreshIndividualCommandLock();
          });
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetCleared, rightSidebar_,
          &panels::RightSidebar::clearSelectedAsset);
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetCleared, this, [this]() {
    manualMapPlotModeEnabled_ = false;
    refreshIndividualCommandLock();
    refreshMissionQueuePanel();
    if (mapWorkspacePanel_ != nullptr) {
      clearPendingMapSelection();
      syncMapInteractionState();
      refreshMissionDraftOverlay();
    }
  });
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetCleared, this,
          [this]() { refreshTelemetryPanel(); });
  connect(rightSidebar_, &panels::RightSidebar::controlActionRequested, this,
          &MainWindow::handleControlAction);
  connect(rightSidebar_, &panels::RightSidebar::configureVideoStreamRequested, this,
          &MainWindow::showConfigureVideoStreamDialog);
  connect(rightSidebar_, &panels::RightSidebar::modeChangeRequested, this,
          &MainWindow::handleModeChange);
  if (missionSidebar_ != nullptr) {
    missionSidebar_->setAvailableAssets(assetPanel_->assets());
    connect(missionSidebar_, &panels::MissionSidebar::draftChanged, this, [this]() {
      refreshMissionDraftOverlay();
      syncMapInteractionState();
    });
    connect(missionSidebar_, &panels::MissionSidebar::plotModeChanged, this, [this](bool enabled) {
      if (enabled && pendingMapSelection_.kind != MapSelectionKind::None) {
        clearPendingMapSelection(false);
      }
      syncMapInteractionState();
    });
    connect(missionSidebar_, &panels::MissionSidebar::uploadRequested, this,
            &MainWindow::handleMissionUploadRequested);
  }
  if (mapWorkspacePanel_ != nullptr) {
    connect(mapWorkspacePanel_, &panels::MapWorkspacePanel::waypointPlotted, this,
            &MainWindow::handleMapWaypointPlotted);
    connect(mapWorkspacePanel_, &panels::MapWorkspacePanel::plotModeChanged, this,
            &MainWindow::handleMapPlotModeChanged);
  }
  if (videoWorkspacePanel_ != nullptr) {
    videoWorkspacePanel_->setAssets(assetPanel_->assets());
    connect(videoWorkspacePanel_, &panels::VideoWorkspacePanel::addExternalCameraRequested, this,
            &MainWindow::showAddExternalCameraDialog);
  }

  setupSwarmControls();

  if (const auto selectedAsset = assetPanel_->selectedAsset(); selectedAsset.has_value()) {
    rightSidebar_->setSelectedAsset(*selectedAsset);
    if (mapWorkspacePanel_ != nullptr) {
      mapWorkspacePanel_->setSelectedAsset(*selectedAsset);
    }
    refreshMissionQueuePanel();
  } else {
    clearPendingMapSelection();
    rightSidebar_->clearSelectedAsset();
    refreshMissionQueuePanel();
    if (mapWorkspacePanel_ != nullptr) {
      mapWorkspacePanel_->setPlotModeEnabled(false);
      mapWorkspacePanel_->clearSelectedAsset();
    }
  }

  setCurrentWorkspaceView(QString::fromLatin1(shell::view_ids::kFlyView));

  return workspaceSplitter;
}

void MainWindow::setCurrentWorkspaceView(const QString& workspaceId) {
  if (workspaceStack_ == nullptr || !workspacesById_.contains(workspaceId)) {
    currentWorkspaceId_ = QString::fromLatin1(shell::view_ids::kFlyView);
    if (workspaceStack_ != nullptr) {
      const QWidget* flyWorkspace =
          workspacesById_.value(QString::fromLatin1(shell::view_ids::kFlyView), nullptr);
      if (flyWorkspace != nullptr) {
        workspaceStack_->setCurrentWidget(const_cast<QWidget*>(flyWorkspace));
      }
    }

    if (mapSidebarStack_ != nullptr && rightSidebar_ != nullptr) {
      mapSidebarStack_->setCurrentWidget(rightSidebar_);
    }
    refreshMissionDraftOverlay();
    syncMapInteractionState();
    return;
  }

  currentWorkspaceId_ = workspaceId;
  workspaceStack_->setCurrentWidget(workspacesById_.value(workspaceId));

  if (mapSidebarStack_ == nullptr || rightSidebar_ == nullptr || missionSidebar_ == nullptr) {
    refreshMissionDraftOverlay();
    syncMapInteractionState();
    return;
  }

  if (workspaceId == QString::fromLatin1(shell::view_ids::kMissionPlanningView)) {
    mapSidebarStack_->setCurrentWidget(missionSidebar_);
  } else {
    mapSidebarStack_->setCurrentWidget(rightSidebar_);
  }

  refreshMissionDraftOverlay();
  syncMapInteractionState();
}

QString MainWindow::resolveOrchestratorRoot(bool allowPrompt) {
  const QString environmentRoot = qEnvironmentVariable("E2C_ORCHESTRATOR_DIR").trimmed();
  QSettings settings;
  const QString savedRoot = settings.value("platform/orchestratorRoot").toString();
  QString developmentRoot;
#ifdef E2C_ORCHESTRATOR_SOURCE_DIR
  developmentRoot = QString::fromUtf8(E2C_ORCHESTRATOR_SOURCE_DIR);
#endif
  const QString resolvedRoot =
      infrastructure::platform::DockerPlatformRuntime::resolveOrchestratorRoot(
          {environmentRoot, savedRoot, developmentRoot});
  if (!resolvedRoot.isEmpty()) {
    return resolvedRoot;
  }

  if (!allowPrompt) {
    return {};
  }
  const QString selectedRoot = QFileDialog::getExistingDirectory(
      this, "Select E2C Platform Orchestrator", savedRoot.isEmpty() ? QDir::homePath() : savedRoot);
  if (selectedRoot.isEmpty()) {
    return {};
  }
  const QString validatedSelection =
      infrastructure::platform::DockerPlatformRuntime::resolveOrchestratorRoot({selectedRoot});
  if (validatedSelection.isEmpty()) {
    QMessageBox::warning(this, "Invalid Orchestrator Folder",
                         "The selected folder does not contain managed-platforms.json and "
                         "docker-compose.managed.yaml.");
    return {};
  }
  settings.setValue("platform/orchestratorRoot", validatedSelection);
  return validatedSelection;
}

bool MainWindow::ensurePlatformRuntime() {
  if (platformRuntime_ != nullptr) {
    return platformRuntime_->configurationError().isEmpty();
  }
  QString root = resolveOrchestratorRoot(false);
  if (root.isEmpty()) {
    root = resolveOrchestratorRoot(true);
  }
  if (root.isEmpty()) {
    return false;
  }
  auto runtime = std::make_unique<infrastructure::platform::DockerPlatformRuntime>(root, this);
  if (!runtime->configurationError().isEmpty()) {
    QMessageBox::warning(this, "Managed Platforms Unavailable", runtime->configurationError());
    return false;
  }
  QSettings().setValue("platform/orchestratorRoot", root);
  platformRuntime_ = std::move(runtime);
  return true;
}

bool MainWindow::stopManagedPlatforms(int timeoutMilliseconds) {
  if (platformRuntime_ == nullptr) {
    return true;
  }
  bool completed = false;
  bool accepted = false;
  QEventLoop loop;
  QTimer timeout;
  timeout.setSingleShot(true);
  connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
  platformRuntime_->stopAll(
      &loop, [&completed, &accepted, &loop](application::platform::PlatformOperationResult result) {
        completed = true;
        accepted = result.accepted;
        loop.quit();
      });
  timeout.start(timeoutMilliseconds);
  loop.exec(QEventLoop::ExcludeUserInputEvents);
  return completed && accepted;
}

void MainWindow::showAddAssetDialog() {
  if (pendingConnectionApi_ != nullptr) {
    QMessageBox::information(this, "Connection In Progress",
                             "Wait for the current vehicle connection to finish first.");
    return;
  }

  const bool hasManagedRuntime = ensurePlatformRuntime();
  const auto managedPlatforms = hasManagedRuntime
                                    ? platformRuntime_->listPlatforms()
                                    : QVector<application::platform::PlatformDefinition>{};
  dialogs::AddAssetDialog dialog(nullptr, this, managedPlatforms);
  QSet<QString> unavailableNetworkEndpoints;
  QSet<int> unavailableMavlinkPorts;
  QSet<int> unavailableSysIds;
  if (assetPanel_ != nullptr) {
    for (const auto& asset : assetPanel_->assets()) {
      unavailableSysIds.insert(asset.sysId);
      if (models::requiresTargetEndpoint(asset.linkType)) {
        unavailableNetworkEndpoints.insert(models::networkEndpointKey(asset));
      }
    }
  }
  for (const auto& connection : assetConnections_) {
    if (connection.platformRuntime.has_value() && connection.platformRuntime->mavlinkHostPort > 0) {
      unavailableMavlinkPorts.insert(connection.platformRuntime->mavlinkHostPort);
    }
  }
  dialog.setUnavailableNetworkEndpoints(unavailableNetworkEndpoints);
  dialog.setUnavailableMavlinkPorts(unavailableMavlinkPorts);
  dialog.setUnavailableSysIds(unavailableSysIds);
  if (dialog.exec() != QDialog::Accepted || assetPanel_ == nullptr) {
    return;
  }

  auto asset = dialog.assetLink();
  const bool provisionManaged = dialog.usesManagedPlatform();
  application::platform::PlatformStartRequest platformRequest;
  if (provisionManaged) {
    platformRequest.platformId = dialog.selectedPlatformId();
    platformRequest.transport = dialog.selectedVehicleTransport();
    platformRequest.mavlinkHostPort = dialog.mavlinkPort();
    platformRequest.serialDevice = dialog.serialDevice();
    platformRequest.serialBaudRate = dialog.serialBaudRate();
  }
  if (const auto* existingAsset = assetUsingSysId(assetPanel_->assets(), asset.sysId);
      existingAsset != nullptr) {
    QMessageBox::warning(
        this, "SysID Already in Use",
        QString("SysID %1 is already assigned to %2. Each asset must use a unique SysID.")
            .arg(asset.sysId)
            .arg(existingAsset->callsign));
    return;
  }
  if (!provisionManaged && models::requiresTargetEndpoint(asset.linkType)) {
    if (const auto* existingAsset = assetUsingNetworkEndpoint(assetPanel_->assets(), asset);
        existingAsset != nullptr) {
      QMessageBox::warning(this, "Endpoint Already in Use",
                           QString("Endpoint %1:%2 is already assigned to %3.")
                               .arg(asset.targetIp)
                               .arg(asset.port)
                               .arg(existingAsset->callsign));
      return;
    }
  }
  if (asset.id.isEmpty()) {
    asset.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  }
  platformRequest.assetId = asset.id;

  if (provisionManaged) {
    if (platformRuntime_ == nullptr) {
      QMessageBox::warning(this, "Managed Platforms Unavailable",
                           "The platform runtime is not configured.");
      return;
    }
    auto* progressDialog = new QProgressDialog("Checking Docker...", "Cancel", 0, 0, this);
    progressDialog->setWindowTitle("Starting Platform Server");
    progressDialog->setWindowModality(Qt::WindowModal);
    progressDialog->setMinimumDuration(0);
    progressDialog->setAutoClose(false);
    progressDialog->setAutoReset(false);
    progressDialog->show();
    auto* operationContext = new QObject(progressDialog);
    QPointer<QProgressDialog> progressGuard(progressDialog);
    connect(progressDialog, &QProgressDialog::canceled, operationContext,
            [operationContext, progressGuard]() {
              operationContext->deleteLater();
              if (progressGuard != nullptr) {
                progressGuard->close();
                progressGuard->deleteLater();
              }
            });

    platformRuntime_->start(
        platformRequest, operationContext,
        [progressGuard](const QString& stage, const QString& detail) {
          if (progressGuard != nullptr) {
            if (stage == "Starting server" || stage == "Waiting for server") {
              progressGuard->setCancelButton(nullptr);
            }
            const QString conciseDetail = detail.size() > 500 ? detail.right(500) : detail;
            progressGuard->setLabelText(QString("%1\n%2").arg(stage, conciseDetail));
          }
        },
        [this, asset, operationContext,
         progressGuard](application::platform::PlatformOperationResult runtimeResult) mutable {
          operationContext->deleteLater();
          if (!runtimeResult.accepted) {
            if (progressGuard != nullptr) {
              progressGuard->close();
              progressGuard->deleteLater();
            }
            QMessageBox::warning(this, "Platform Server Failed",
                                 runtimeResult.message +
                                     (runtimeResult.details.isEmpty()
                                          ? QString()
                                          : QString("\n\n%1").arg(runtimeResult.details)));
            return;
          }

          asset.targetIp = "127.0.0.1";
          asset.port = runtimeResult.handle.grpcHostPort;
          asset.linkType = "TCP";
          asset.managedPlatform = true;
          asset.platformId = runtimeResult.handle.platformId;
          if (progressGuard != nullptr) {
            progressGuard->setCancelButton(nullptr);
            progressGuard->setLabelText(QString("Connecting to %1...").arg(asset.callsign));
          }

          auto* grpcVehicleCommandApi =
              new infrastructure::vehicle::QGrpcVehicleCommandApi(asset.assetTypeId);
          pendingConnectionApi_.reset(grpcVehicleCommandApi);
          grpcVehicleCommandApi->connectAsync(
              runtimeResult.handle.grpcEndpoint.toStdString(), this,
              [this, asset, runtimeHandle = runtimeResult.handle,
               progressGuard](application::vehicle::CommandResult connectionResult) mutable {
                if (progressGuard != nullptr) {
                  progressGuard->close();
                  progressGuard->deleteLater();
                }
                auto vehicleCommandApi = std::move(pendingConnectionApi_);
                if (!connectionResult.accepted) {
                  if (platformRuntime_ != nullptr) {
                    platformRuntime_->stop(runtimeHandle, this, [](auto) {});
                  }
                  QMessageBox::warning(this, "Connection Failed",
                                       QString::fromStdString(connectionResult.message));
                  updateLinkStatus();
                  return;
                }
                if (assetPanel_ == nullptr) {
                  return;
                }
                assetPanel_->addAsset(asset);
                if (missionSidebar_ != nullptr) {
                  missionSidebar_->setAvailableAssets(assetPanel_->assets());
                }
                if (videoWorkspacePanel_ != nullptr) {
                  videoWorkspacePanel_->setAssets(assetPanel_->assets());
                }
                assetConnections_.push_back({asset, std::move(vehicleCommandApi), runtimeHandle});
                updateLinkStatus();
                refreshTelemetryPanel();
              });
        });
    return;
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

    auto* grpcVehicleCommandApi =
        new infrastructure::vehicle::QGrpcVehicleCommandApi(asset.assetTypeId);
    pendingConnectionApi_.reset(grpcVehicleCommandApi);

    QPointer<QProgressDialog> progressDialogGuard(progressDialog);
    grpcVehicleCommandApi->connectAsync(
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
            updateLinkStatus();
            return;
          }

          if (assetPanel_ == nullptr) {
            return;
          }

          assetPanel_->addAsset(asset);
          if (missionSidebar_ != nullptr) {
            missionSidebar_->setAvailableAssets(assetPanel_->assets());
          }
          if (videoWorkspacePanel_ != nullptr) {
            videoWorkspacePanel_->setAssets(assetPanel_->assets());
          }
          assetConnections_.push_back({asset, std::move(vehicleCommandApi)});
          updateLinkStatus();
          refreshTelemetryPanel();
        });
    return;
  }

  assetPanel_->addAsset(asset);
  if (missionSidebar_ != nullptr) {
    missionSidebar_->setAvailableAssets(assetPanel_->assets());
  }
  if (videoWorkspacePanel_ != nullptr) {
    videoWorkspacePanel_->setAssets(assetPanel_->assets());
  }
  assetConnections_.push_back({asset, nullptr});
  updateLinkStatus();
  refreshTelemetryPanel();
}

void MainWindow::showConfigureVideoStreamDialog(const models::AssetLink& asset) {
  if (assetPanel_ == nullptr) {
    return;
  }

  bool accepted = false;
  const QString initialValue = asset.videoStreamUrl.trimmed();
  const QString videoStreamUrl = QInputDialog::getText(
      this, "Configure Stream Feed", QString("Enter the SRT relay URL for %1.").arg(asset.callsign),
      QLineEdit::Normal, initialValue, &accepted);
  if (!accepted) {
    return;
  }

  const QString trimmedVideoStreamUrl = videoStreamUrl.trimmed();
  if (trimmedVideoStreamUrl.isEmpty()) {
    QMessageBox::warning(this, "Stream Feed Required",
                         "Provide an SRT relay URL such as srt://relay-host:port.");
    return;
  }

  if (!isSrtUrl(trimmedVideoStreamUrl)) {
    QMessageBox::warning(this, "Invalid Stream Feed",
                         "The video stream feed must start with srt://");
    return;
  }

  if (!assetPanel_->updateAssetVideoStream(asset.id, trimmedVideoStreamUrl)) {
    QMessageBox::warning(this, "Stream Feed Update Failed",
                         "The selected drone could not be updated.");
    return;
  }

  for (auto& assetConnection : assetConnections_) {
    if (assetConnection.asset.id == asset.id) {
      assetConnection.asset.videoStreamUrl = trimmedVideoStreamUrl;
    }
  }

  if (videoWorkspacePanel_ != nullptr) {
    videoWorkspacePanel_->setAssets(assetPanel_->assets());
  }

  refreshTelemetryPanel();
}

void MainWindow::showAddExternalCameraDialog() {
  if (videoWorkspacePanel_ == nullptr) {
    return;
  }

  bool accepted = false;
  const QString videoStreamUrl = QInputDialog::getText(
      this, "Add External Camera", "Enter the SRT relay URL for the external camera.",
      QLineEdit::Normal, QString(), &accepted);
  if (!accepted) {
    return;
  }

  const QString trimmedVideoStreamUrl = videoStreamUrl.trimmed();
  if (trimmedVideoStreamUrl.isEmpty()) {
    QMessageBox::warning(this, "Stream Feed Required",
                         "Provide an SRT relay URL such as srt://relay-host:port.");
    return;
  }

  if (!isSrtUrl(trimmedVideoStreamUrl)) {
    QMessageBox::warning(this, "Invalid Stream Feed",
                         "The video stream feed must start with srt://");
    return;
  }

  videoWorkspacePanel_->addExternalCameraFeed(QString(), trimmedVideoStreamUrl);
}

void MainWindow::removeAsset(const models::AssetLink& asset) {
  if (assetPanel_ == nullptr) {
    return;
  }

  AssetConnection* connection = findConnection(asset);
  const bool hadCommandLink = connection != nullptr && connection->api != nullptr;
  const auto managedRuntime = connection != nullptr ? connection->platformRuntime : std::nullopt;
  const QString assetLabel = asset.callsign.trimmed().isEmpty() ? asset.id : asset.callsign;
  const QString prompt =
      hadCommandLink ? QString("Disconnect %1 and remove it from the asset roster?").arg(assetLabel)
                     : QString("Remove %1 from the asset roster?").arg(assetLabel);
  if (QMessageBox::question(this, hadCommandLink ? "Disconnect Asset" : "Remove Asset", prompt,
                            QMessageBox::Yes | QMessageBox::Cancel,
                            QMessageBox::Cancel) != QMessageBox::Yes) {
    return;
  }

  const QString swarmGroupId =
      swarmController_ != nullptr ? swarmController_->activeGroupForAsset(asset.id) : QString();
  if (!swarmGroupId.isEmpty() && swarmController_ != nullptr &&
      domain::swarm::isActiveSwarmState(swarmController_->state(swarmGroupId))) {
    if (!confirmStopSwarmForAsset(asset)) {
      return;
    }
  }

  if (!assetPanel_->removeAsset(asset)) {
    return;
  }

  if (swarmController_ != nullptr) {
    swarmController_->removeAsset(asset.id);
    if (!swarmGroupId.isEmpty() && !swarmController_->group(swarmGroupId).has_value()) {
      if (pendingMapSelection_.kind == MapSelectionKind::SwarmDestination &&
          pendingMapSelection_.swarmGroupId == swarmGroupId) {
        clearPendingMapSelection();
      }
      if (mapWorkspacePanel_ != nullptr) {
        mapWorkspacePanel_->clearSwarmDestination(swarmGroupId);
      }
      QMessageBox::information(
          this, "Swarm Group Removed",
          "The swarm group was deleted because fewer than three members remain.");
    }
  }

  std::optional<application::vehicle::CommandResult> disconnectResult;
  if (connection != nullptr && connection->api != nullptr) {
    disconnectResult = connection->api->disconnect();
  }

  if (managedRuntime.has_value() && platformRuntime_ != nullptr) {
    platformRuntime_->stop(
        *managedRuntime, this, [this](application::platform::PlatformOperationResult result) {
          if (!result.accepted) {
            QMessageBox::warning(this, "Managed Platform Cleanup",
                                 result.message + (result.details.isEmpty()
                                                       ? QString()
                                                       : QString("\n%1").arg(result.details)));
          }
        });
  }

  assetConnections_.erase(std::remove_if(assetConnections_.begin(), assetConnections_.end(),
                                         [&asset](const AssetConnection& assetConnection) {
                                           return assetLinksMatch(assetConnection.asset, asset);
                                         }),
                          assetConnections_.end());
  uploadedMissionStatesByAssetId_.remove(asset.id);

  if (pendingMapSelection_.asset.has_value() &&
      assetLinksMatch(*pendingMapSelection_.asset, asset)) {
    clearPendingMapSelection();
  }

  if (mapWorkspacePanel_ != nullptr) {
    mapWorkspacePanel_->removeAsset(asset);
  }

  if (missionSidebar_ != nullptr) {
    missionSidebar_->setAvailableAssets(assetPanel_->assets());
  }
  if (videoWorkspacePanel_ != nullptr) {
    videoWorkspacePanel_->setAssets(assetPanel_->assets());
  }

  refreshMissionDraftOverlay();
  refreshMissionQueuePanel();
  refreshTelemetryPanel();
  updateLinkStatus();

  if (disconnectResult.has_value() && !disconnectResult->accepted) {
    QMessageBox::warning(
        this, "Disconnect Warning",
        QString("Removed %1 from the roster, but the disconnect request reported: %2")
            .arg(assetLabel, QString::fromStdString(disconnectResult->message)));
  }
}

void MainWindow::handleControlAction(const QString& actionId, const models::AssetLink& asset) {
  const QString commandLabel = controlActionLabel(actionId);
  if (!allowIndividualCommand(asset, commandLabel)) {
    return;
  }
  AssetConnection* connection = findConnection(asset);
  if (connection == nullptr || connection->api == nullptr) {
    showCommandResult(
        commandLabel, asset,
        {false,
         QString("No live command link is available for %1.").arg(asset.callsign).toStdString()});
    return;
  }

  if (actionId == "onMap") {
    if (mapWorkspacePanel_ == nullptr) {
      showCommandResult(commandLabel, asset,
                        {false, "Map home-point selection is unavailable in this workspace."});
      return;
    }

    PendingMapSelection selection;
    selection.kind = MapSelectionKind::Home;
    selection.asset = asset;
    armMapSelection(std::move(selection));
    syncMapInteractionState();
    QMessageBox::information(
        this, "Select Home Point",
        QString("Click a point on the map to set the RTL home point for %1.").arg(asset.callsign));
    return;
  }

  if (actionId == "gotoLocation") {
    if (mapWorkspacePanel_ == nullptr) {
      showCommandResult(commandLabel, asset,
                        {false, "Map-based goto selection is unavailable in this workspace."});
      return;
    }

    // The confirmation below runs a modal event loop, so keep our own copy of the
    // asset rather than a reference into the emitting panel's state.
    const models::AssetLink gotoAsset = asset;

    // A target plotted on the map earlier may be stale, so it is only used once
    // the operator confirms that exact point for this goto.
    const auto confirmPlottedTarget = [this,
                                       &gotoAsset](const domain::navigation::GeoPoint& target) {
      QMessageBox prompt(QMessageBox::Question, "Confirm Goto Target",
                         QString("A goto target is already plotted on the map for %1 at:\n\n"
                                 "Latitude: %2\nLongitude: %3\n\n"
                                 "Send %1 to this plotted point, or pick a new point on the map?")
                             .arg(gotoAsset.callsign)
                             .arg(target.latitude, 0, 'f', 6)
                             .arg(target.longitude, 0, 'f', 6),
                         QMessageBox::NoButton, this);
      auto* goToPlottedButton = prompt.addButton("Go To Plotted Point", QMessageBox::AcceptRole);
      auto* pickNewButton = prompt.addButton("Pick New Point", QMessageBox::ActionRole);
      auto* cancelButton = prompt.addButton(QMessageBox::Cancel);
      prompt.setDefaultButton(pickNewButton);
      prompt.setEscapeButton(cancelButton);
      prompt.exec();
      if (prompt.clickedButton() == goToPlottedButton) {
        return helpers::PlottedGotoTargetChoice::GoToPlottedTarget;
      }
      if (prompt.clickedButton() == pickNewButton) {
        return helpers::PlottedGotoTargetChoice::PickNewTarget;
      }
      return helpers::PlottedGotoTargetChoice::Cancel;
    };

    const auto resolution = helpers::resolveManualGotoTarget(
        mapWorkspacePanel_->assetGotoTarget(gotoAsset), confirmPlottedTarget);
    if (resolution.action == helpers::ManualGotoTargetResolution::Action::Abort) {
      return;
    }

    if (resolution.action == helpers::ManualGotoTargetResolution::Action::Dispatch &&
        resolution.target.has_value()) {
      clearPendingMapSelection();
      manualMapPlotModeEnabled_ = false;
      mapWorkspacePanel_->setPlotModeEnabled(false);
      syncMapInteractionState();
      sendGotoLocation(gotoAsset, resolution.target->latitude, resolution.target->longitude);
      return;
    }

    PendingMapSelection selection;
    selection.kind = MapSelectionKind::Goto;
    selection.asset = gotoAsset;
    armMapSelection(std::move(selection));
    syncMapInteractionState();
    QMessageBox::information(this, "Select Goto Target",
                             QString("Click a point on the map to choose a goto target for %1.")
                                 .arg(gotoAsset.callsign));
    return;
  }

  const auto finishCommand = [this, asset,
                              commandLabel](const application::vehicle::CommandResult& result) {
    if (!hasAssetConnection(asset)) {
      return;
    }

    showCommandResult(commandLabel, asset, result);
    if (result.accepted) {
      refreshTelemetryPanel();
    }
  };

  if (actionId == "armSystem") {
    connection->api->armAsync(false, this, finishCommand);
    return;
  }

  if (actionId == "safe") {
    connection->api->disarmAsync(false, this, finishCommand);
    return;
  }

  if (actionId == "pauseMission") {
    connection->api->pauseMissionAsync(this, finishCommand);
    return;
  }

  if (actionId == "resumeMission") {
    connection->api->resumeMissionAsync(this, finishCommand);
    return;
  }

  if (actionId == "startMission" || actionId == "startPatrol") {
    auto operation = std::make_shared<MissionStartOperationState>();
    auto* progressDialog = new QProgressDialog("Preparing mission start...", "Cancel", 0, 0, this);
    progressDialog->setWindowTitle("Start Mission");
    progressDialog->setWindowModality(Qt::WindowModal);
    progressDialog->setAutoClose(false);
    progressDialog->setAutoReset(false);
    progressDialog->show();
    operation->progressDialog = progressDialog;

    auto* timeoutTimer = new QTimer(progressDialog);
    timeoutTimer->setSingleShot(true);
    operation->timeoutTimer = timeoutTimer;

    std::function<void(const QString&)> beginMissionStartStep;
    std::function<void(application::vehicle::CommandResult)> finishMissionStart;

    finishMissionStart = [this, asset, commandLabel,
                          operation](const application::vehicle::CommandResult& result) {
      if (operation->finished) {
        return;
      }

      if (!hasAssetConnection(asset)) {
        operation->finished = true;
        if (operation->timeoutTimer != nullptr) {
          operation->timeoutTimer->stop();
        }
        if (operation->progressDialog != nullptr) {
          operation->progressDialog->close();
          operation->progressDialog->deleteLater();
        }
        return;
      }

      operation->finished = true;
      if (operation->timeoutTimer != nullptr) {
        operation->timeoutTimer->stop();
      }
      if (operation->progressDialog != nullptr) {
        operation->progressDialog->close();
        operation->progressDialog->deleteLater();
      }

      if (result.accepted && !asset.id.isEmpty() &&
          uploadedMissionStatesByAssetId_.contains(asset.id)) {
        auto missionState = uploadedMissionStatesByAssetId_.value(asset.id);
        missionState.started = true;
        uploadedMissionStatesByAssetId_.insert(asset.id, missionState);
      }

      refreshMissionDraftOverlay();
      refreshMissionQueuePanel();
      refreshTelemetryPanel();
      showCommandResult(commandLabel, asset, result);
    };

    beginMissionStartStep = [operation](const QString& stepDescription) {
      operation->stepDescription = stepDescription;
      if (operation->progressDialog != nullptr) {
        operation->progressDialog->setLabelText(stepDescription);
      }
      if (operation->timeoutTimer != nullptr) {
        operation->timeoutTimer->start(kMissionStartStepTimeoutMs);
      }
    };

    connect(progressDialog, &QProgressDialog::canceled, this,
            [operation, finishMissionStart]() mutable {
              if (operation->finished) {
                return;
              }

              operation->cancelled = true;
              finishMissionStart({false, "Mission start cancelled."});
            });
    connect(timeoutTimer, &QTimer::timeout, this, [operation, finishMissionStart]() mutable {
      if (operation->finished) {
        return;
      }

      operation->cancelled = true;
      finishMissionStart({false, QString("Mission start timed out while %1.")
                                     .arg(operation->stepDescription)
                                     .toStdString()});
    });

    auto liveConnectionForAsset = [this, asset]() -> AssetConnection* {
      auto* liveConnection = findConnection(asset);
      if (liveConnection == nullptr || liveConnection->api == nullptr) {
        return nullptr;
      }

      return liveConnection;
    };

    auto startMissionAfterPreparation = [this, operation, beginMissionStartStep,
                                         liveConnectionForAsset, finishMissionStart,
                                         asset]() mutable {
      if (operation->finished || operation->cancelled) {
        return;
      }

      if (!hasAssetConnection(asset)) {
        return;
      }

      AssetConnection* liveConnection = liveConnectionForAsset();
      if (liveConnection == nullptr) {
        return;
      }

      beginMissionStartStep("starting mission");
      liveConnection->api->startMissionAsync(
          this, [this, asset, operation,
                 finishMissionStart](const application::vehicle::CommandResult& result) mutable {
            if (operation->finished || operation->cancelled) {
              return;
            }

            if (!hasAssetConnection(asset)) {
              return;
            }

            finishMissionStart(result);
          });
    };

    if (!isUavAsset(asset)) {
      startMissionAfterPreparation();
      return;
    }

    const auto telemetry = connection->api->latestTelemetry();
    const bool requiresTakeoff =
        telemetry.has_value() ? shouldAutoTakeoffBeforeMissionStart(*telemetry) : false;
    const bool requiresLoiter =
        requiresTakeoff || !telemetry.has_value() || !isLoiterFlightMode(*telemetry);

    double takeoffAltitudeMeters = 10.0;
    if (!asset.id.isEmpty() && uploadedMissionStatesByAssetId_.contains(asset.id)) {
      const auto missionState = uploadedMissionStatesByAssetId_.value(asset.id);
      if (!missionState.waypoints.isEmpty() &&
          std::isfinite(missionState.waypoints.first().altitudeMeters)) {
        takeoffAltitudeMeters = std::max(10.0, missionState.waypoints.first().altitudeMeters);
      }
    }

    auto ensureLoiterAndStart = [this, asset, operation, requiresLoiter, liveConnectionForAsset,
                                 beginMissionStartStep, startMissionAfterPreparation,
                                 finishMissionStart]() mutable {
      if (operation->finished || operation->cancelled) {
        return;
      }

      if (!hasAssetConnection(asset)) {
        return;
      }

      if (!requiresLoiter) {
        startMissionAfterPreparation();
        return;
      }

      AssetConnection* liveConnection = liveConnectionForAsset();
      if (liveConnection == nullptr) {
        return;
      }

      beginMissionStartStep("switching to loiter");
      liveConnection->api->setHoldModeAsync(
          this, [this, asset, operation, startMissionAfterPreparation,
                 finishMissionStart](const application::vehicle::CommandResult& result) mutable {
            if (operation->finished || operation->cancelled) {
              return;
            }

            if (!hasAssetConnection(asset)) {
              operation->finished = true;
              if (operation->timeoutTimer != nullptr) {
                operation->timeoutTimer->stop();
              }
              if (operation->progressDialog != nullptr) {
                operation->progressDialog->close();
                operation->progressDialog->deleteLater();
              }
              return;
            }

            if (!result.accepted) {
              finishMissionStart(
                  {false, QString("Failed to switch to Loiter before mission start: %1")
                              .arg(QString::fromStdString(result.message))
                              .toStdString()});
              return;
            }

            refreshTelemetryPanel();
            startMissionAfterPreparation();
          });
    };

    if (!requiresTakeoff) {
      ensureLoiterAndStart();
      return;
    }

    beginMissionStartStep("taking off");
    connection->api->takeoffAsync(
        takeoffAltitudeMeters, this,
        [this, asset, operation, ensureLoiterAndStart,
         finishMissionStart](const application::vehicle::CommandResult& result) mutable {
          if (operation->finished || operation->cancelled) {
            return;
          }

          if (!hasAssetConnection(asset)) {
            operation->finished = true;
            if (operation->timeoutTimer != nullptr) {
              operation->timeoutTimer->stop();
            }
            if (operation->progressDialog != nullptr) {
              operation->progressDialog->close();
              operation->progressDialog->deleteLater();
            }
            return;
          }

          if (!result.accepted) {
            finishMissionStart({false, QString("Failed to take off before mission start: %1")
                                           .arg(QString::fromStdString(result.message))
                                           .toStdString()});
            return;
          }

          refreshTelemetryPanel();
          ensureLoiterAndStart();
        });
    return;
  }

  if (actionId == "clearQueue") {
    connection->api->deleteMissionAsync(
        this, [this, asset, commandLabel](const application::vehicle::CommandResult& result) {
          if (!hasAssetConnection(asset)) {
            return;
          }

          if (result.accepted && !asset.id.isEmpty()) {
            uploadedMissionStatesByAssetId_.remove(asset.id);
            refreshMissionDraftOverlay();
            refreshMissionQueuePanel();
          }

          showCommandResult(commandLabel, asset, result);
          if (result.accepted) {
            refreshTelemetryPanel();
          }
        });
    return;
  }

  if (actionId == "setHere") {
    const auto currentPosition = vehiclePositionFromTelemetry(*connection->api);
    if (!currentPosition.has_value()) {
      finishCommand({false, "Live vehicle position is unavailable, so home cannot be set here."});
      return;
    }

    const auto homePosition = *currentPosition;
    connection->api->setHomeAsync(homePosition, this,
                                  [this, asset, homePosition, finishCommand](
                                      const application::vehicle::CommandResult& result) {
                                    if (!hasAssetConnection(asset)) {
                                      return;
                                    }

                                    if (result.accepted && mapWorkspacePanel_ != nullptr) {
                                      mapWorkspacePanel_->setAssetHomeLocation(
                                          asset, homePosition.latitude, homePosition.longitude);
                                    }
                                    finishCommand(result);
                                  });
    return;
  }

  if (actionId == "homeRtl" || actionId == "rtl" || actionId == "rtb") {
    connection->api->setReturnModeAsync(this, finishCommand);
    return;
  }

  if (actionId == "takeoff") {
    bool accepted = false;
    const double altitudeMeters = QInputDialog::getDouble(
        this, "Takeoff Altitude",
        QString("Enter the takeoff altitude for %1 in meters.").arg(asset.callsign), 10.0, 1.0,
        500.0, 1, &accepted);
    if (!accepted) {
      return;
    }

    connection->api->takeoffAsync(altitudeMeters, this, finishCommand);
    return;
  }

  if (actionId == "land" || actionId == "surface") {
    connection->api->setLandModeAsync(this, finishCommand);
    return;
  }

  if (actionId == "loiter" || actionId == "holdStation" || actionId == "abortDive") {
    connection->api->setHoldModeAsync(this, finishCommand);
    return;
  }

  if (actionId == "intercept" || actionId == "diveToDepth" || actionId == "pingSonar") {
    finishCommand(unsupportedCommandResult(commandLabel));
    return;
  }

  finishCommand(unsupportedCommandResult(commandLabel));
}

void MainWindow::handleModeChange(const QString& mode, const models::AssetLink& asset) {
  if (!allowIndividualCommand(asset, mode)) {
    return;
  }
  AssetConnection* connection = findConnection(asset);
  if (connection == nullptr || connection->api == nullptr) {
    showCommandResult(
        mode, asset,
        {false,
         QString("No live command link is available for %1.").arg(asset.callsign).toStdString()});
    return;
  }

  const auto finishModeChange = [this, asset,
                                 mode](const application::vehicle::CommandResult& result) {
    if (!hasAssetConnection(asset)) {
      return;
    }

    showCommandResult(mode, asset, result);
    if (result.accepted) {
      refreshTelemetryPanel();
    }
  };

  if (mode == "Loiter" || mode == "Hold Station" || mode == "Station Keep") {
    connection->api->setHoldModeAsync(this, finishModeChange);
    return;
  }

  if (mode == "Guided" || mode == "Intercept" || mode == "Dive") {
    finishModeChange(unsupportedCommandResult(mode));
    return;
  }

  if (mode == "Mission" || mode == "Patrol" || mode == "Survey") {
    connection->api->setMissionModeAsync(this, finishModeChange);
    return;
  }

  if (mode == "RTL" || mode == "RTB") {
    connection->api->setReturnModeAsync(this, finishModeChange);
    return;
  }

  if (mode == "Surface") {
    connection->api->setLandModeAsync(this, finishModeChange);
    return;
  }

  finishModeChange(unsupportedCommandResult(mode));
}

void MainWindow::armMapSelection(PendingMapSelection selection) {
  clearPendingMapSelection();
  selection.restoreMissionPlotMode = missionSidebar_ != nullptr &&
                                     missionSidebar_->isEditingMission() &&
                                     missionSidebar_->isPlotModeEnabled();
  pendingMapSelection_ = std::move(selection);
  if (pendingMapSelection_.restoreMissionPlotMode) {
    missionSidebar_->setPlotModeEnabled(false);
  }
}

void MainWindow::clearPendingMapSelection(bool restoreMissionPlotMode) {
  const bool shouldRestore = pendingMapSelection_.restoreMissionPlotMode;
  pendingMapSelection_ = {};
  if (restoreMissionPlotMode && shouldRestore && missionSidebar_ != nullptr &&
      missionSidebar_->isEditingMission()) {
    missionSidebar_->setPlotModeEnabled(true);
  }
}

void MainWindow::handleMapWaypointPlotted(double latitude, double longitude) {
  if (pendingMapSelection_.kind == MapSelectionKind::SwarmDestination &&
      swarmController_ != nullptr) {
    const QString groupId = pendingMapSelection_.swarmGroupId;
    const auto group = swarmController_->group(groupId);
    QString error;
    const auto relativeAltitude = pendingMapSelection_.swarmRelativeAltitudeMeters;
    clearPendingMapSelection();
    manualMapPlotModeEnabled_ = false;
    syncMapInteractionState();
    if (!group.has_value() || !swarmController_->setDestination(groupId, {latitude, longitude, 0.0},
                                                                relativeAltitude, &error)) {
      QMessageBox::warning(this, "Set Swarm Destination",
                           error.isEmpty() ? "The swarm group no longer exists." : error);
      return;
    }
    if (mapWorkspacePanel_ != nullptr) {
      QStringList memberAssetIds;
      memberAssetIds.reserve(static_cast<qsizetype>(group->memberAssetIds.size()));
      for (const auto& memberAssetId : group->memberAssetIds) {
        memberAssetIds.append(QString::fromStdString(memberAssetId));
      }
      mapWorkspacePanel_->setSwarmDestination(groupId, QString::fromStdString(group->name),
                                              latitude, longitude, memberAssetIds);
    }
    refreshSwarmPanel();
    return;
  }

  if (currentWorkspaceId_ == QString::fromLatin1(shell::view_ids::kMissionPlanningView) &&
      missionSidebar_ != nullptr && missionSidebar_->isEditingMission() &&
      missionSidebar_->isPlotModeEnabled()) {
    missionSidebar_->addWaypoint(latitude, longitude);
    return;
  }

  if (pendingMapSelection_.kind != MapSelectionKind::Home &&
      pendingMapSelection_.kind != MapSelectionKind::Goto) {
    if (mapWorkspacePanel_ != nullptr && assetPanel_ != nullptr) {
      if (const auto selectedAsset = assetPanel_->selectedAsset(); selectedAsset.has_value()) {
        mapWorkspacePanel_->setAssetGotoTarget(*selectedAsset, latitude, longitude);
      }
    }
    return;
  }

  const bool isHomeSelection = pendingMapSelection_.kind == MapSelectionKind::Home;
  const auto asset = *pendingMapSelection_.asset;
  if (isHomeSelection && !allowIndividualCommand(asset, "Set Home")) {
    clearPendingMapSelection();
    manualMapPlotModeEnabled_ = false;
    syncMapInteractionState();
    return;
  }
  clearPendingMapSelection();

  if (mapWorkspacePanel_ != nullptr) {
    manualMapPlotModeEnabled_ = false;
    mapWorkspacePanel_->setPlotModeEnabled(false);
    syncMapInteractionState();
    if (!isHomeSelection) {
      mapWorkspacePanel_->setAssetGotoTarget(asset, latitude, longitude);
    }
  }

  AssetConnection* connection = findConnection(asset);
  if (connection == nullptr || connection->api == nullptr) {
    showCommandResult(
        isHomeSelection ? "Set Home" : "Goto Location", asset,
        {false,
         QString("No live command link is available for %1.").arg(asset.callsign).toStdString()});
    return;
  }

  if (isHomeSelection) {
    const auto telemetry = connection->api->latestTelemetry();
    if (!telemetry.has_value()) {
      showCommandResult("Set Home", asset, {false, "Live vehicle telemetry is unavailable."});
      return;
    }

    const auto altitudeMeters = application::vehicle::mslAltitudeMeters(*telemetry);
    if (!altitudeMeters.has_value()) {
      showCommandResult(
          "Set Home", asset,
          {false, "Vehicle MSL altitude is unavailable, so home cannot be set from the map."});
      return;
    }

    connection->api->setHomeAsync(
        {latitude, longitude, *altitudeMeters}, this,
        [this, asset, latitude, longitude](const application::vehicle::CommandResult& result) {
          if (!hasAssetConnection(asset)) {
            return;
          }

          if (result.accepted && mapWorkspacePanel_ != nullptr) {
            mapWorkspacePanel_->setAssetHomeLocation(asset, latitude, longitude);
          }
          showCommandResult("Set Home", asset, result);
          if (result.accepted) {
            refreshTelemetryPanel();
          }
        });
    return;
  }

  sendGotoLocation(asset, latitude, longitude);
}

void MainWindow::handleMapPlotModeChanged(bool enabled) {
  if (!enabled) {
    if (pendingMapSelection_.kind != MapSelectionKind::None) {
      clearPendingMapSelection();
    } else if (missionSidebar_ != nullptr && missionSidebar_->isEditingMission()) {
      missionSidebar_->setPlotModeEnabled(false);
    }
    manualMapPlotModeEnabled_ = false;
    syncMapInteractionState();
    return;
  }

  if (currentWorkspaceId_ == QString::fromLatin1(shell::view_ids::kMissionPlanningView) &&
      missionSidebar_ != nullptr && missionSidebar_->isEditingMission()) {
    clearPendingMapSelection(false);
    missionSidebar_->setPlotModeEnabled(true);
    return;
  }

  if (pendingMapSelection_.kind != MapSelectionKind::None) {
    syncMapInteractionState();
    return;
  }

  if (assetPanel_ == nullptr || !assetPanel_->selectedAsset().has_value()) {
    manualMapPlotModeEnabled_ = false;
    syncMapInteractionState();
    return;
  }

  manualMapPlotModeEnabled_ = true;
  syncMapInteractionState();
}

void MainWindow::handleMissionUploadRequested() {
  if (missionSidebar_ == nullptr || assetPanel_ == nullptr) {
    return;
  }

  const auto missionDraft = missionSidebar_->draft();
  if (missionDraft.waypoints.isEmpty()) {
    QMessageBox::warning(this, "Mission Upload", "Add at least one waypoint before uploading.");
    return;
  }

  if (missionDraft.assignedAssetIds.isEmpty()) {
    QMessageBox::warning(this, "Mission Upload",
                         "Select at least one asset in the Add To Queue section.");
    return;
  }

  QVector<domain::navigation::GeoPoint> uploadedWaypoints;
  uploadedWaypoints.reserve(missionDraft.waypoints.size());
  for (const auto& waypoint : missionDraft.waypoints) {
    auto uploadedWaypoint = waypoint.location;
    uploadedWaypoint.altitudeMeters = waypoint.altitudeMeters;
    uploadedWaypoints.append(uploadedWaypoint);
  }

  struct PendingMissionUpload {
    QString assetId;
    QString callsign;
    application::vehicle::VehicleCommandApi* api = nullptr;
    std::vector<domain::mission::MissionItem> missionItems;
  };

  QStringList resultLines;
  int successCount = 0;
  std::vector<PendingMissionUpload> pendingUploads;

  for (const auto& assetId : missionDraft.assignedAssetIds) {
    const auto assetIt = std::find_if(
        assetPanel_->assets().cbegin(), assetPanel_->assets().cend(),
        [&assetId](const models::AssetLink& candidate) { return candidate.id == assetId; });
    if (assetIt == assetPanel_->assets().cend()) {
      resultLines.append(QString("%1: asset is no longer available.").arg(assetId));
      continue;
    }

    if (swarmController_ != nullptr && swarmController_->isAssetControlled(assetIt->id)) {
      const QString groupId = swarmController_->activeGroupForAsset(assetIt->id);
      const auto group = swarmController_->group(groupId);
      resultLines.append(QString("%1: upload blocked while assigned to swarm group %2.")
                             .arg(assetIt->callsign, group.has_value()
                                                         ? QString::fromStdString(group->name)
                                                         : groupId));
      continue;
    }

    AssetConnection* connection = findConnection(*assetIt);
    if (connection == nullptr || connection->api == nullptr) {
      resultLines.append(QString("%1: no live command link is available.").arg(assetIt->callsign));
      continue;
    }

    std::optional<domain::navigation::GeoPoint> missionStartAnchor;
    if (const auto telemetry = connection->api->latestTelemetry(); telemetry.has_value()) {
      missionStartAnchor = missionStartAnchorFromTelemetry(*telemetry);
    }

    auto missionItems = buildMissionItemsForDraft(missionDraft, missionStartAnchor);
    if (std::holds_alternative<QString>(missionItems)) {
      resultLines.append(QString("%1: %2").arg(assetIt->callsign, std::get<QString>(missionItems)));
      continue;
    }

    pendingUploads.push_back(
        {assetId, assetIt->callsign, connection->api.get(),
         std::get<std::vector<domain::mission::MissionItem>>(std::move(missionItems))});
  }

  const bool uploadsAttempted = !pendingUploads.empty();

  if (pendingUploads.empty()) {
    refreshMissionDraftOverlay();
    refreshMissionQueuePanel();
    const QString dialogTitle = successCount > 0   ? "Mission Upload Complete"
                                : uploadsAttempted ? "Mission Upload Failed"
                                                   : "Mission Validation Failed";
    QMessageBox::information(this, dialogTitle, resultLines.join('\n'));
    return;
  }

  auto* progressDialog = new QProgressDialog("Uploading mission...", QString(), 0,
                                             static_cast<int>(pendingUploads.size()), this);
  progressDialog->setWindowTitle("Mission Upload");
  progressDialog->setWindowModality(Qt::WindowModal);
  progressDialog->setCancelButton(nullptr);
  progressDialog->setAutoClose(false);
  progressDialog->setAutoReset(false);
  progressDialog->setValue(0);
  progressDialog->show();

  struct MissionUploadState {
    QPointer<QProgressDialog> progressDialog;
    QStringList resultLines;
    QString missionTitle;
    QVector<domain::navigation::GeoPoint> uploadedWaypoints;
    int completedCount = 0;
    int totalCount = 0;
    int successCount = 0;
  };

  auto uploadState = std::make_shared<MissionUploadState>();
  uploadState->progressDialog = progressDialog;
  uploadState->resultLines = resultLines;
  uploadState->missionTitle = missionDraft.title;
  uploadState->uploadedWaypoints = uploadedWaypoints;
  uploadState->totalCount = static_cast<int>(pendingUploads.size());

  auto finalizeUploads = [this, uploadState]() {
    if (uploadState->progressDialog != nullptr) {
      uploadState->progressDialog->close();
      uploadState->progressDialog->deleteLater();
    }

    refreshMissionDraftOverlay();
    refreshMissionQueuePanel();
    QMessageBox::information(
        this, uploadState->successCount > 0 ? "Mission Upload Complete" : "Mission Upload Failed",
        uploadState->resultLines.join('\n'));
  };

  for (const auto& pendingUpload : pendingUploads) {
    pendingUpload.api->uploadMissionAsync(
        pendingUpload.missionItems, this,
        [this, uploadState, pendingUpload,
         finalizeUploads](application::vehicle::CommandResult result) mutable {
          if (!hasAssetConnection(pendingUpload.assetId)) {
            ++uploadState->completedCount;
            if (uploadState->progressDialog != nullptr) {
              uploadState->progressDialog->setValue(uploadState->completedCount);
            }
            if (uploadState->completedCount >= uploadState->totalCount) {
              finalizeUploads();
            }
            return;
          }

          if (result.accepted) {
            uploadedMissionStatesByAssetId_.insert(
                pendingUpload.assetId, UploadedMissionState{uploadState->missionTitle,
                                                            uploadState->uploadedWaypoints, false});
            uploadState->resultLines.append(
                QString("%1: uploaded. Use Start Mission from the control panel to begin.")
                    .arg(pendingUpload.callsign));
            ++uploadState->successCount;
          } else {
            uploadState->resultLines.append(QString("%1: %2").arg(
                pendingUpload.callsign, QString::fromStdString(result.message)));
          }

          ++uploadState->completedCount;
          if (uploadState->progressDialog != nullptr) {
            uploadState->progressDialog->setValue(uploadState->completedCount);
          }

          if (uploadState->completedCount >= uploadState->totalCount) {
            finalizeUploads();
          }
        });
  }
}

void MainWindow::syncMapInteractionState() {
  if (mapWorkspacePanel_ == nullptr) {
    return;
  }

  bool plotModeEnabled = pendingMapSelection_.kind != MapSelectionKind::None;

  if (!plotModeEnabled &&
      currentWorkspaceId_ == QString::fromLatin1(shell::view_ids::kMissionPlanningView) &&
      missionSidebar_ != nullptr && missionSidebar_->isEditingMission() &&
      missionSidebar_->isPlotModeEnabled()) {
    plotModeEnabled = true;
  }

  if (!plotModeEnabled && manualMapPlotModeEnabled_ && assetPanel_ != nullptr &&
      assetPanel_->selectedAsset().has_value()) {
    plotModeEnabled = true;
  }

  mapWorkspacePanel_->setPlotModeEnabled(plotModeEnabled);
}

void MainWindow::refreshMissionDraftOverlay() {
  if (mapWorkspacePanel_ == nullptr) {
    return;
  }

  if (currentWorkspaceId_ == QString::fromLatin1(shell::view_ids::kMissionPlanningView) &&
      missionSidebar_ != nullptr && missionSidebar_->isEditingMission()) {
    QVector<domain::navigation::GeoPoint> waypoints;
    const auto missionDraft = missionSidebar_->draft();
    waypoints.reserve(missionDraft.waypoints.size());
    for (const auto& waypoint : missionDraft.waypoints) {
      waypoints.append(waypoint.location);
    }
    mapWorkspacePanel_->setMissionDraftWaypoints(waypoints);
    mapWorkspacePanel_->clearActiveMissionWaypoints();
    return;
  }

  mapWorkspacePanel_->clearMissionDraftWaypoints();

  if (assetPanel_ == nullptr) {
    mapWorkspacePanel_->clearActiveMissionWaypoints();
    return;
  }

  const auto selectedAsset = assetPanel_->selectedAsset();
  if (!selectedAsset.has_value() || selectedAsset->id.isEmpty() ||
      !uploadedMissionStatesByAssetId_.contains(selectedAsset->id)) {
    mapWorkspacePanel_->clearActiveMissionWaypoints();
    return;
  }

  mapWorkspacePanel_->setActiveMissionWaypoints(
      uploadedMissionStatesByAssetId_.value(selectedAsset->id).waypoints);
}

void MainWindow::refreshMissionQueuePanel() {
  if (rightSidebar_ == nullptr || assetPanel_ == nullptr) {
    return;
  }

  const auto selectedAsset = assetPanel_->selectedAsset();
  if (!selectedAsset.has_value() || selectedAsset->id.isEmpty()) {
    rightSidebar_->setMissionQueueEntries({}, "Select an asset to view mission queue.");
    return;
  }

  if (!uploadedMissionStatesByAssetId_.contains(selectedAsset->id)) {
    rightSidebar_->setMissionQueueEntries({}, "No mission uploaded.");
    return;
  }

  const auto missionState = uploadedMissionStatesByAssetId_.value(selectedAsset->id);
  const QString missionTitle =
      missionState.title.trimmed().isEmpty() ? QString("Uploaded Mission") : missionState.title;
  const QStringList entries = {
      missionTitle,
      QString("%1 waypoint%2")
          .arg(missionState.waypoints.size())
          .arg(missionState.waypoints.size() == 1 ? "" : "s"),
      missionState.started ? QString("Status: Active") : QString("Status: Uploaded"),
  };
  rightSidebar_->setMissionQueueEntries(entries, QString());
}

void MainWindow::sendGotoLocation(const models::AssetLink& asset, double latitude,
                                  double longitude) {
  if (!allowIndividualCommand(asset, "Goto Location")) {
    return;
  }
  AssetConnection* connection = findConnection(asset);
  if (connection == nullptr || connection->api == nullptr) {
    showCommandResult(
        "Goto Location", asset,
        {false,
         QString("No live command link is available for %1.").arg(asset.callsign).toStdString()});
    return;
  }

  std::optional<double> suggestedAltitudeMeters;
  if (const auto telemetry = connection->api->latestTelemetry(); telemetry.has_value()) {
    suggestedAltitudeMeters = application::vehicle::relativeAltitudeMeters(*telemetry);
  }

  const double minAltitudeMeters = minimumGotoAltitudeMeters(asset);
  bool accepted = false;
  const double altitudeMeters = QInputDialog::getDouble(
      this, "Goto Altitude",
      QString("Enter the target altitude for %1 relative to home (meters).").arg(asset.callsign),
      std::max(suggestedAltitudeMeters.value_or(10.0), minAltitudeMeters), minAltitudeMeters,
      1000.0, 1, &accepted);
  if (!accepted) {
    return;
  }

  const auto confirmationThresholdMeters = lowAltitudeConfirmationThresholdMeters(asset);
  if (confirmationThresholdMeters.has_value() && altitudeMeters < *confirmationThresholdMeters) {
    const auto confirmation = QMessageBox::question(
        this, "Confirm Low Altitude Goto",
        QString("The selected goto altitude for %1 is %2 m relative to home, which is below "
                "the %3 m safety threshold. Do you want to continue?")
            .arg(asset.callsign)
            .arg(QString::number(altitudeMeters, 'f', 1))
            .arg(QString::number(*confirmationThresholdMeters, 'f', 1)),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (confirmation != QMessageBox::Yes) {
      return;
    }
  }

  connection->api->gotoLocationAsync(
      {latitude, longitude, altitudeMeters}, this,
      [this, asset](const application::vehicle::CommandResult& result) {
        if (!hasAssetConnection(asset)) {
          return;
        }

        showCommandResult("Goto Location", asset, result);
        if (result.accepted) {
          refreshTelemetryPanel();
        }
      });
}

void MainWindow::refreshTelemetryPanel() {
  if (rightSidebar_ == nullptr) {
    return;
  }

  refreshSwarmPanel();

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
                                           *telemetry->longitudeDeg, telemetry->headingDeg);

      if (application::vehicle::vehicleAssertsValidHome(*telemetry) &&
          telemetry->homeLatitudeDeg.has_value() && telemetry->homeLongitudeDeg.has_value()) {
        mapWorkspacePanel_->setAssetHomeLocation(assetConnection.asset, *telemetry->homeLatitudeDeg,
                                                 *telemetry->homeLongitudeDeg);
      } else {
        mapWorkspacePanel_->clearAssetHomeLocation(assetConnection.asset);
      }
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

bool MainWindow::hasAssetConnection(const models::AssetLink& asset) const {
  return findConnection(asset) != nullptr;
}

bool MainWindow::hasAssetConnection(const QString& assetId) const {
  if (assetId.isEmpty()) {
    return false;
  }

  const auto assetConnectionIt = std::find_if(assetConnections_.cbegin(), assetConnections_.cend(),
                                              [&assetId](const AssetConnection& assetConnection) {
                                                return assetConnection.asset.id == assetId;
                                              });
  return assetConnectionIt != assetConnections_.cend();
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

  if (topBar_ != nullptr) {
    topBar_->setLinkStatus(linkStatusText(connectedCount, selectedAsset, connectedSelectedAsset));
  }

  if (statusStrip_ == nullptr) {
    return;
  }

  const int trackedAssetCount = assetPanel_ != nullptr
                                    ? static_cast<int>(assetPanel_->assets().size())
                                    : static_cast<int>(assetConnections_.size());
  if (connectedCount <= 0) {
    statusStrip_->setHealthState(shell::StatusStripWidget::HealthState::Offline);
    statusStrip_->setStatusMessage(trackedAssetCount <= 0 ? "No assets connected"
                                                          : "No live command links");
    return;
  }

  if (connectedCount < trackedAssetCount) {
    statusStrip_->setHealthState(shell::StatusStripWidget::HealthState::Degraded);
    statusStrip_->setStatusMessage(
        QString("%1 of %2 command links connected").arg(connectedCount).arg(trackedAssetCount));
    return;
  }

  statusStrip_->setHealthState(shell::StatusStripWidget::HealthState::Nominal);
  statusStrip_->setStatusMessage(connectedCount == 1
                                     ? "1 command link connected"
                                     : QString("%1 command links connected").arg(connectedCount));
}

void MainWindow::showCommandResult(const QString& commandLabel, const models::AssetLink& asset,
                                   const application::vehicle::CommandResult& result) {
  const QString detail = QString::fromStdString(result.message).trimmed();
  const QString message = detail.isEmpty() ? QString("%1: %2 command %3.")
                                                 .arg(asset.callsign, commandLabel,
                                                      result.accepted ? "accepted" : "failed")
                                           : QString("%1: %2").arg(asset.callsign, detail);
  auto* messageBox =
      new QMessageBox(result.accepted ? QMessageBox::Information : QMessageBox::Warning,
                      result.accepted ? QString("%1 Sent").arg(commandLabel)
                                      : QString("%1 Failed").arg(commandLabel),
                      message, QMessageBox::Ok, this);
  messageBox->setAttribute(Qt::WA_DeleteOnClose);
  messageBox->setModal(false);
  messageBox->setWindowModality(Qt::NonModal);
  messageBox->open();
}

} // namespace e2c::ui::main_window
