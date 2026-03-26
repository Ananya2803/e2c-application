#include "ui/main_window/MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[]) {
  QApplication app(argc, argv);
  app.setApplicationName("e2c");
  app.setOrganizationName("E2C");

  e2c::ui::main_window::MainWindow window;
  window.show();

  return app.exec();
}
