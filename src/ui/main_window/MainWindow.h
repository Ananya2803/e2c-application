#pragma once

#include <QMainWindow>

namespace e2c::ui::main_window {

class MainWindow : public QMainWindow {
 public:
  explicit MainWindow(QWidget *parent = nullptr);
};

}  // namespace e2c::ui::main_window
