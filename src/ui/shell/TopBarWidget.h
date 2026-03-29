#pragma once

#include <QWidget>

class QLabel;

namespace e2c::ui::shell {

class TopBarWidget : public QWidget {
public:
  explicit TopBarWidget(QWidget* parent = nullptr);

private:
  void updateClock();

  QLabel* clockLabel_ = nullptr;
};

} // namespace e2c::ui::shell
