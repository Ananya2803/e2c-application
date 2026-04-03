#pragma once

#include <QString>
#include <QWidget>

class QLabel;
class QTabBar;

namespace e2c::ui::shell {

namespace view_ids {

inline constexpr char kFlyView[] = "fly";
inline constexpr char kVideoView[] = "video";
inline constexpr char kMissionPlanningView[] = "mission-planning";
inline constexpr char kReplayView[] = "replay";

} // namespace view_ids

class TopBarWidget : public QWidget {
  Q_OBJECT

public:
  explicit TopBarWidget(QWidget* parent = nullptr);
  void setLinkStatus(const QString& statusText);

signals:
  void currentViewChanged(const QString& workspaceId);

private:
  void updateClock();

  QLabel* linkStatusLabel_ = nullptr;
  QLabel* clockLabel_ = nullptr;
  QTabBar* views_ = nullptr;
};

} // namespace e2c::ui::shell
