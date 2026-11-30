#pragma once

#include "application/voice/VoiceToolTypes.h"

#include <QString>
#include <QWidget>

class QAction;
class QLabel;
class QMenu;
class QTabBar;
class QToolButton;

namespace e2c::ui::shell {

namespace view_ids {

inline constexpr char kFlyView[] = "fly";
inline constexpr char kVideoView[] = "video";
inline constexpr char kSensorView[] = "sensors";
inline constexpr char kMissionPlanningView[] = "mission-planning";
inline constexpr char kReplayView[] = "replay";

} // namespace view_ids

class TopBarWidget : public QWidget {
  Q_OBJECT

public:
  explicit TopBarWidget(QWidget* parent = nullptr);
  // `connected` colours the link pill: nominal when any command link is up, offline otherwise.
  void setLinkStatus(const QString& statusText, bool connected);
  void setVoiceState(application::voice::VoiceSessionState state);
  void setVoiceHotkeyName(const QString& hotkeyName);
  // Adds a checkable button beside the mic that triggers `action` (e.g. a dock's
  // toggleViewAction), so a panel hidden at startup can be opened without speaking.
  void setVoicePanelAction(QAction* action);
  // Adds a settings button at the right edge that opens `menu` (theme, panels). Not owned.
  void setSettingsMenu(QMenu* menu);

signals:
  void currentViewChanged(const QString& workspaceId);
  // Press-and-hold push-to-talk from the mic button.
  void micPressed();
  void micReleased();

private:
  void updateClock();
  void updateMicTooltip();

  QLabel* linkStatusLabel_ = nullptr;
  QLabel* clockLabel_ = nullptr;
  QTabBar* views_ = nullptr;
  QToolButton* micButton_ = nullptr;
  QToolButton* voicePanelButton_ = nullptr;
  QToolButton* settingsButton_ = nullptr;
  QString voiceHotkeyName_;
};

} // namespace e2c::ui::shell
