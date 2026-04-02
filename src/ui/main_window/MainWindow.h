#pragma once

#include <QMainWindow>

class QStackedWidget;

namespace e2c::ui::panels {
class AssetRosterPanel;
class RightSidebar;
} // namespace e2c::ui::panels

namespace e2c::ui::main_window {

class MainWindow : public QMainWindow {
public:
  explicit MainWindow(QWidget* parent = nullptr);

private:
  QWidget* buildCentralShell();
  QWidget* buildPlaceholderWorkspace(const QString& title, const QString& description);
  QWidget* buildWorkspace();
  void setCurrentWorkspaceView(int index);
  void showAddAssetDialog();

  panels::AssetRosterPanel* assetPanel_ = nullptr;
  panels::RightSidebar* rightSidebar_ = nullptr;
  QStackedWidget* workspaceStack_ = nullptr;
};

} // namespace e2c::ui::main_window
