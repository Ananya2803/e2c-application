#include "ui/main_window/MainWindow.h"

#include <QLabel>
#include <QWidget>

namespace e2c::ui::main_window {

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
  setWindowTitle("e2c");
  resize(1280, 800);

  auto *placeholder = new QLabel("Implment UI", this);
  placeholder->setAlignment(Qt::AlignCenter);

  setCentralWidget(placeholder);
}

} // namespace e2c::ui::main_window
