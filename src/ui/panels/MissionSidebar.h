#pragma once

#include <QVector>
#include <QWidget>

class QTabBar;
class QVBoxLayout;

namespace e2c::ui::panels {

class MissionSidebar : public QWidget {
public:
  explicit MissionSidebar(QWidget* parent = nullptr);

private:
  void updateMissionVisibility();

  QTabBar* filterTabs_ = nullptr;
  QVBoxLayout* missionListLayout_ = nullptr;
  QVector<QWidget*> missionCards_;
};

} // namespace e2c::ui::panels
