#pragma once

#include "domain/navigation/GeoPoint.h"
#include "ui/widgets/MapWidget.h"

#include <vector>
#include <QWidget>

namespace e2c::ui::panels {

class MapWorkspacePanel : public QWidget {
  Q_OBJECT

public:
  explicit MapWorkspacePanel(QWidget* parent = nullptr);

  void setAssetLocation(double latitude, double longitude);
  void clearPlotPoints();
  const std::vector<domain::navigation::GeoPoint>& plottedWaypoints() const;
  void setPlotModeEnabled(bool enabled);

signals:
  void waypointPlotted(double latitude, double longitude);

private:
  void onWaypointPlotted(double latitude, double longitude);

private:
  widgets::MapWidget* mapWidget_ = nullptr;
  std::vector<domain::navigation::GeoPoint> plottedWaypoints_;
};

} // namespace e2c::ui::panels
