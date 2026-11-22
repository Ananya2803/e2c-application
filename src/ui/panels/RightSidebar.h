#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "ui/models/AssetLink.h"

#include <QString>
#include <QStringList>
#include <QWidget>

namespace e2c::ui::panels {
class ControlPanel;
class TelemetryPanel;
class SwarmPanel;
} // namespace e2c::ui::panels

namespace e2c::ui::panels {

class RightSidebar : public QWidget {
  Q_OBJECT

public:
  explicit RightSidebar(QWidget* parent = nullptr);

  // Narrowest width that still fits the control buttons; 360 px is the default width.
  static constexpr int kMinimumWidth = 340;

  void clearSelectedAsset();
  void setSelectedAsset(const models::AssetLink& asset);
  void setIndividualCommandsEnabled(bool enabled, const QString& reason = {});
  void setMissionQueueEntries(const QStringList& entries, const QString& placeholderText);
  void clearTelemetry();
  void setTelemetry(const application::vehicle::TelemetrySnapshot& telemetry);
  SwarmPanel* swarmPanel() const;

signals:
  void controlActionRequested(const QString& actionId, const models::AssetLink& asset);
  void configureVideoStreamRequested(const models::AssetLink& asset);
  void modeChangeRequested(const QString& mode, const models::AssetLink& asset);

private:
  ControlPanel* controlPanel_ = nullptr;
  TelemetryPanel* telemetryPanel_ = nullptr;
  SwarmPanel* swarmPanel_ = nullptr;
};

} // namespace e2c::ui::panels
