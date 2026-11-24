#include "ui/main_window/MainWindow.h"
#include "ui/panels/AssetRosterPanel.h"
#include "ui/panels/MapWorkspacePanel.h"
#include "ui/panels/MissionSidebar.h"
#include "ui/panels/RightSidebar.h"
#include "ui/panels/VoiceAssistantPanel.h"

#include <QApplication>
#include <QDir>
#include <QDockWidget>
#include <QStackedWidget>
#include <QToolButton>
#include <QtTest/QtTest>

#include <utility>
#include <vector>

namespace {

// Smallest screen the main window has to fit: a 2560x1600 panel at 200% scaling, a 1366x768
// laptop or a 1920x1080 panel at 150% all give roughly this many logical pixels.
constexpr int kSmallScreenWidth = 1280;
constexpr int kSmallScreenHeight = 720;

template <typename T> T* findWidget(const QWidget& root) {
  for (auto* child : root.findChildren<QWidget*>()) {
    if (auto* match = dynamic_cast<T*>(child); match != nullptr) {
      return match;
    }
  }
  return nullptr;
}

QString describe(const QSize& size) {
  return QString("%1x%2").arg(size.width()).arg(size.height());
}

QRect rectInWindow(const QWidget* widget, const QWidget& window) {
  return QRect(widget->mapTo(&window, QPoint(0, 0)), widget->size());
}

struct MainWindowParts {
  QWidget* assetRoster = nullptr;
  QWidget* mapWorkspace = nullptr;
  QWidget* mapSidebar = nullptr;
  QDockWidget* voiceDock = nullptr;
};

MainWindowParts findParts(const e2c::ui::main_window::MainWindow& window) {
  MainWindowParts parts;
  parts.assetRoster = findWidget<e2c::ui::panels::AssetRosterPanel>(window);
  parts.mapWorkspace = window.findChild<QWidget*>("flyviewWorkspacePanel");
  parts.mapSidebar = window.findChild<QStackedWidget*>("mapSidebarStack");
  parts.voiceDock = window.findChild<QDockWidget*>("voiceAssistantDock");
  return parts;
}

// Effective minimum width of each column, for failure messages.
QString minimumWidthsReport(const e2c::ui::main_window::MainWindow& window) {
  const auto parts = findParts(window);
  const std::vector<std::pair<QString, QWidget*>> columns = {
      {"roster", parts.assetRoster},       {"map", parts.mapWorkspace},
      {"sidebar", parts.mapSidebar},       {"voiceDock", parts.voiceDock},
      {"central", window.centralWidget()},
  };
  QStringList entries;
  for (const auto& [name, widget] : columns) {
    if (widget == nullptr) {
      entries.append(name + "=missing");
      continue;
    }
    const int explicitMinimum = widget->minimumWidth();
    entries.append(QString("%1=%2").arg(name).arg(
        explicitMinimum > 0 ? explicitMinimum : widget->minimumSizeHint().width()));
  }
  return entries.join(' ');
}

bool showNormalAt(e2c::ui::main_window::MainWindow& window, const QSize& size) {
  window.setWindowState(Qt::WindowNoState);
  window.resize(size);
  window.show();
  const bool exposed = QTest::qWaitForWindowExposed(&window);
  QCoreApplication::processEvents();
  return exposed;
}

} // namespace

class MainWindowLayoutTests : public QObject {
  Q_OBJECT

private slots:
  void init();
  void cleanup();
  void mapWorkspaceMinimumWidthLeavesRoomForSidebars();
  void mainWindowMinimumSizeFitsSmallScreen();
  void mainWindowLaysOutWithoutOverlapOnSmallScreen();
  void mainWindowKeepsDefaultPanelWidthsOnLargeScreen();
  void sidebarsShrinkAndScrollInsteadOfFixedSizes();
  void voicePanelToggleOpensAndClosesDock();
};

void MainWindowLayoutTests::init() {
  qputenv("E2C_DISABLE_WEBENGINE_IN_TESTS", "1");
}

void MainWindowLayoutTests::cleanup() {
  qunsetenv("E2C_DISABLE_WEBENGINE_IN_TESTS");
}

void MainWindowLayoutTests::mapWorkspaceMinimumWidthLeavesRoomForSidebars() {
  // MapWorkspacePanel hosts the WebEngine map, which tests can't construct, so check the width
  // it asks for directly. It must leave room for the roster, the sidebar and the voice dock.
  using e2c::ui::panels::AssetRosterPanel;
  using e2c::ui::panels::MapWorkspacePanel;
  using e2c::ui::panels::RightSidebar;
  using e2c::ui::panels::VoiceAssistantPanel;
  QVERIFY(MapWorkspacePanel::kMinimumWidth <= 400);
  QVERIFY(AssetRosterPanel::kMinimumWidth + MapWorkspacePanel::kMinimumWidth +
              RightSidebar::kMinimumWidth + VoiceAssistantPanel::kMinimumWidth <
          kSmallScreenWidth);

  // The test stand-in for the map asks for the same width, so the window checks below measure
  // the same minimum as the real application.
  e2c::ui::main_window::MainWindow window;
  const auto parts = findParts(window);
  QVERIFY(parts.mapWorkspace != nullptr);
  QCOMPARE(parts.mapWorkspace->minimumWidth(), MapWorkspacePanel::kMinimumWidth);
}

void MainWindowLayoutTests::mainWindowMinimumSizeFitsSmallScreen() {
  e2c::ui::main_window::MainWindow window;
  window.show();
  QVERIFY(QTest::qWaitForWindowExposed(&window));
  QCoreApplication::processEvents();

  const auto parts = findParts(window);
  QVERIFY(parts.voiceDock != nullptr);
  // The voice dock starts closed; the window must still fit a small screen once it is opened.
  QVERIFY(!parts.voiceDock->isVisible());
  parts.voiceDock->show();
  QCoreApplication::processEvents();
  QVERIFY(parts.voiceDock->isVisible());

  const QSize hint = window.minimumSizeHint();
  const QSize minimum = window.minimumSize();
  QVERIFY2(hint.width() <= kSmallScreenWidth && hint.height() <= kSmallScreenHeight,
           qPrintable("minimumSizeHint " + describe(hint) + ": " + minimumWidthsReport(window)));
  QVERIFY2(minimum.width() <= kSmallScreenWidth && minimum.height() <= kSmallScreenHeight,
           qPrintable("minimumSize " + describe(minimum) + ": " + minimumWidthsReport(window)));
}

void MainWindowLayoutTests::mainWindowLaysOutWithoutOverlapOnSmallScreen() {
  e2c::ui::main_window::MainWindow window;
  QVERIFY(showNormalAt(window, QSize(kSmallScreenWidth, kSmallScreenHeight)));
  QCOMPARE(window.size(), QSize(kSmallScreenWidth, kSmallScreenHeight));

  const auto parts = findParts(window);
  QVERIFY(parts.assetRoster != nullptr);
  QVERIFY(parts.mapWorkspace != nullptr);
  QVERIFY(parts.mapSidebar != nullptr);
  QVERIFY(parts.voiceDock != nullptr);
  QVERIFY(!parts.voiceDock->isVisible());
  // Check the layout with the voice dock open, its widest arrangement.
  parts.voiceDock->show();
  QCoreApplication::processEvents();
  QVERIFY(parts.voiceDock->isVisible());

  const std::vector<std::pair<QString, QWidget*>> panels = {
      {"asset roster", parts.assetRoster},
      {"map workspace", parts.mapWorkspace},
      {"map sidebar", parts.mapSidebar},
      {"voice dock", parts.voiceDock},
  };

  const QRect windowRect = window.rect();
  for (std::size_t i = 0; i < panels.size(); ++i) {
    const auto& [name, widget] = panels[i];
    const QRect rect = rectInWindow(widget, window);
    QVERIFY2(windowRect.contains(rect), qPrintable(name + " leaves the window"));
    QVERIFY2(widget->width() >= widget->minimumWidth(),
             qPrintable(name + " is squeezed below its minimum width"));
    for (std::size_t j = i + 1; j < panels.size(); ++j) {
      const auto& [otherName, other] = panels[j];
      QVERIFY2(!rect.intersects(rectInWindow(other, window)),
               qPrintable(name + " overlaps " + otherName));
    }
  }

  // Left to right: roster, map, sidebar, voice dock.
  QVERIFY(rectInWindow(parts.assetRoster, window).right() <
          rectInWindow(parts.mapWorkspace, window).left());
  QVERIFY(rectInWindow(parts.mapWorkspace, window).right() <
          rectInWindow(parts.mapSidebar, window).left());
  QVERIFY(rectInWindow(parts.mapSidebar, window).right() <
          rectInWindow(parts.voiceDock, window).left());
}

void MainWindowLayoutTests::mainWindowKeepsDefaultPanelWidthsOnLargeScreen() {
  e2c::ui::main_window::MainWindow window;
  QVERIFY(showNormalAt(window, QSize(1600, 920)));

  const auto parts = findParts(window);
  QVERIFY(parts.assetRoster != nullptr);
  QVERIFY(parts.mapSidebar != nullptr);
  QCOMPARE(parts.assetRoster->width(), 300);
  QCOMPARE(parts.mapSidebar->width(), 360);
}

void MainWindowLayoutTests::sidebarsShrinkAndScrollInsteadOfFixedSizes() {
  using e2c::ui::panels::AssetRosterPanel;
  using e2c::ui::panels::MissionSidebar;
  using e2c::ui::panels::RightSidebar;

  AssetRosterPanel roster;
  QCOMPARE(roster.minimumWidth(), AssetRosterPanel::kMinimumWidth);
  QVERIFY(roster.maximumWidth() > 300);

  // Tall pages scroll instead of forcing their full height onto the window.
  RightSidebar rightSidebar;
  QCOMPARE(rightSidebar.minimumWidth(), RightSidebar::kMinimumWidth);
  QVERIFY(rightSidebar.maximumWidth() > 360);
  QVERIFY2(rightSidebar.minimumSizeHint().height() < 400,
           qPrintable(describe(rightSidebar.minimumSizeHint())));

  MissionSidebar missionSidebar;
  QCOMPARE(missionSidebar.minimumWidth(), MissionSidebar::kMinimumWidth);
  QVERIFY(missionSidebar.maximumWidth() > 360);
  QVERIFY2(missionSidebar.minimumSizeHint().height() < 400,
           qPrintable(describe(missionSidebar.minimumSizeHint())));
}

void MainWindowLayoutTests::voicePanelToggleOpensAndClosesDock() {
  e2c::ui::main_window::MainWindow window;
  QVERIFY(showNormalAt(window, QSize(1600, 920)));

  const auto parts = findParts(window);
  auto* toggle = window.findChild<QToolButton*>("voicePanelButton");
  QVERIFY(parts.voiceDock != nullptr);
  QVERIFY(toggle != nullptr);
  QVERIFY(!parts.voiceDock->isVisible());
  QVERIFY(!toggle->isChecked());

  toggle->click();
  QCoreApplication::processEvents();
  QVERIFY(parts.voiceDock->isVisible());
  QVERIFY(toggle->isChecked());

  toggle->click();
  QCoreApplication::processEvents();
  QVERIFY(!parts.voiceDock->isVisible());
  QVERIFY(!toggle->isChecked());
}

int main(int argc, char* argv[]) {
#ifdef Q_OS_WIN
  // The offscreen platform looks for fonts inside the Qt kit, which ships none on Windows. Without
  // real fonts every label measures far wider than on a desktop, so point it at the system fonts.
  if (qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR")) {
    const QString windowsDir = qEnvironmentVariable("WINDIR", QStringLiteral("C:/Windows"));
    qputenv("QT_QPA_FONTDIR", QDir(windowsDir).filePath(QStringLiteral("Fonts")).toLocal8Bit());
  }
#endif
  QApplication app(argc, argv);
  MainWindowLayoutTests tests;
  QTEST_SET_MAIN_SOURCE_PATH
  return QTest::qExec(&tests, argc, argv);
}
#include "MainWindowLayoutTests.moc"
