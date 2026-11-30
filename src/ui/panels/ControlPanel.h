#pragma once

#include "ui/models/AssetLink.h"

#include <optional>
#include <QString>
#include <QStringList>
#include <QWidget>

class QLabel;
class QComboBox;
class QListWidget;

namespace e2c::ui::widgets {
class ActionButtonGroup;
}

namespace e2c::ui::panels {

class ControlPanel : public QWidget {
  Q_OBJECT

public:
  explicit ControlPanel(QWidget* parent = nullptr);

  void clearSelectedAsset();
  void setSelectedAsset(const models::AssetLink& asset);
  void setIndividualCommandsEnabled(bool enabled, const QString& reason = {});
  void setMissionQueueEntries(const QStringList& entries, const QString& placeholderText);

signals:
  void controlActionRequested(const QString& actionId, const models::AssetLink& asset);
  void modeChangeRequested(const QString& mode, const models::AssetLink& asset);

private:
  void applyControlProfile(const models::AssetLink* asset);

  QLabel* selectedVehicleLabel_ = nullptr;
  QLabel* selectedVehicleTypeLabel_ = nullptr;
  QLabel* commandLockLabel_ = nullptr;
  QLabel* missionQueuePlaceholderLabel_ = nullptr;
  QLabel* tacticalEmptyHint_ = nullptr;
  // Shown instead of the vehicle and command sections while no asset is selected.
  QLabel* noSelectionState_ = nullptr;
  QWidget* vehicleSections_ = nullptr;
  QComboBox* modeSelector_ = nullptr;
  QListWidget* missionQueueList_ = nullptr;
  widgets::ActionButtonGroup* masterArmActions_ = nullptr;
  widgets::ActionButtonGroup* missionQueueActions_ = nullptr;
  widgets::ActionButtonGroup* tacticalActions_ = nullptr;
  widgets::ActionButtonGroup* homePointActions_ = nullptr;
  std::optional<models::AssetLink> selectedAsset_;
  bool individualCommandsEnabled_ = true;
};

} // namespace e2c::ui::panels
