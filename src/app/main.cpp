#include "ui/icons/AppIcon.h"
#include "ui/main_window/MainWindow.h"
#include "ui/theme/Theme.h"

#include <QApplication>
#include <QSettings>
#include <QtGlobal>

int main(int argc, char* argv[]) {
  qputenv("QT_MEDIA_BACKEND", "ffmpeg");

  QApplication app(argc, argv);
  app.setApplicationName("e2c");
  app.setOrganizationName("E2C");
  app.setWindowIcon(e2c::ui::icons::createAppIcon());
  e2c::ui::theme::applyTheme(e2c::ui::theme::loadThemePreference(QSettings()));

  e2c::ui::main_window::MainWindow window;
  window.setWindowIcon(e2c::ui::icons::createAppIcon());
  window.show();

  return app.exec();
}
