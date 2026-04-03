#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "ui/models/AssetLink.h"

#include <QHash>
#include <QMainWindow>
#include <QString>

#include <memory>
#include <optional>

class QStackedWidget;
class QTimer;

namespace e2c::ui::panels {
class AssetRosterPanel;
class MapWorkspacePanel;
class RightSidebar;
} // namespace e2c::ui::panels

namespace e2c::ui::shell {
class TopBarWidget;
}

namespace e2c::ui::main_window {

class MainWindow : public QMainWindow {
public:
  explicit MainWindow(QWidget* parent = nullptr);

private:
  QWidget* buildCentralShell();
  QWidget* buildFlyWorkspace();
  QWidget* buildPlaceholderWorkspace(const QString& title, const QString& description);
  QWidget* buildWorkspace();
  void setCurrentWorkspaceView(const QString& workspaceId);
  void showAddAssetDialog();
  void refreshTelemetryPanel();

  panels::AssetRosterPanel* assetPanel_ = nullptr;
  panels::MapWorkspacePanel* mapWorkspacePanel_ = nullptr;
  panels::RightSidebar* rightSidebar_ = nullptr;
  shell::TopBarWidget* topBar_ = nullptr;
  QTimer* telemetryRefreshTimer_ = nullptr;
  QStackedWidget* workspaceStack_ = nullptr;
  QHash<QString, QWidget*> workspacesById_;
  std::unique_ptr<application::vehicle::VehicleCommandApi> vehicleCommandApi_;
  std::optional<models::AssetLink> connectedAsset_;
};

} // namespace e2c::ui::main_window
