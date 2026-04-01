#pragma once

#include <QMainWindow>

namespace e2c::ui::panels {
class AssetRosterPanel;
}

namespace e2c::ui::main_window {

class MainWindow : public QMainWindow {
public:
  explicit MainWindow(QWidget* parent = nullptr);

private:
  QWidget* buildCentralShell();
  QWidget* buildWorkspace();
  void showAddAssetDialog();

  panels::AssetRosterPanel* assetPanel_ = nullptr;
};

} // namespace e2c::ui::main_window
