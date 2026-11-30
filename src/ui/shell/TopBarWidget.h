#pragma once

#include "application/voice/VoiceToolTypes.h"

#include <QString>
#include <QWidget>

class QAction;
class QLabel;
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
  void setLinkStatus(const QString& statusText);
  void setVoiceState(application::voice::VoiceSessionState state);
  void setVoiceHotkeyName(const QString& hotkeyName);
  // Adds a checkable button beside the mic that triggers `action` (e.g. a dock's
  // toggleViewAction), so a panel hidden at startup can be opened without speaking.
  void setVoicePanelAction(QAction* action);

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
  QString voiceHotkeyName_;
};

} // namespace e2c::ui::shell
