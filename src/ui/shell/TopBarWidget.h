#pragma once

#include <QWidget>

class QLabel;
class QTabBar;

namespace e2c::ui::shell {

class TopBarWidget : public QWidget {
  Q_OBJECT

public:
  explicit TopBarWidget(QWidget* parent = nullptr);

signals:
  void currentViewChanged(int index);

private:
  void updateClock();

  QLabel* clockLabel_ = nullptr;
  QTabBar* views_ = nullptr;
};

} // namespace e2c::ui::shell
