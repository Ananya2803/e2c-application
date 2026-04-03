#pragma once

#include "domain/navigation/GeoPoint.h"
#include "ui/models/AssetLink.h"
#include "ui/widgets/MapWidget.h"

#include <vector>
#include <QWidget>

namespace e2c::ui::panels {

class MapWorkspacePanel : public QWidget {
  Q_OBJECT

public:
  explicit MapWorkspacePanel(QWidget* parent = nullptr);

  void setAssetLocation(const models::AssetLink& asset, double latitude, double longitude);
  void setAssetHomeLocation(const models::AssetLink& asset, double latitude, double longitude);
  void clearAssetHomeLocation(const models::AssetLink& asset);
  void setSelectedAsset(const models::AssetLink& asset);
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
