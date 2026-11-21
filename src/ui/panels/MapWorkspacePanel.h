#pragma once

#include "domain/navigation/GeoPoint.h"
#include "ui/models/AssetLink.h"
#include "ui/widgets/MapWidget.h"

#include <QWidget>
#include <QHash>
#include <QVector>
#include <optional>

namespace e2c::ui::panels {

class MapWorkspacePanel : public QWidget {
  Q_OBJECT

public:
  explicit MapWorkspacePanel(QWidget* parent = nullptr);

  // Narrowest the map may get before the window stops shrinking.
  static constexpr int kMinimumWidth = 360;

  void setAssetLocation(const models::AssetLink& asset, double latitude, double longitude,
                        std::optional<double> headingDeg = std::nullopt);
  void removeAsset(const models::AssetLink& asset);
  void setAssetHomeLocation(const models::AssetLink& asset, double latitude, double longitude);
  void clearAssetHomeLocation(const models::AssetLink& asset);
  void setAssetGotoTarget(const models::AssetLink& asset, double latitude, double longitude);
  void clearAssetGotoTarget(const models::AssetLink& asset);
  std::optional<domain::navigation::GeoPoint> assetGotoTarget(const models::AssetLink& asset) const;
  void setSwarmDestination(const QString& groupId, const QString& label, double latitude,
                           double longitude, const QStringList& memberAssetIds);
  void clearSwarmDestination(const QString& groupId);
  void setMissionDraftWaypoints(const QVector<domain::navigation::GeoPoint>& waypoints);
  void clearMissionDraftWaypoints();
  void setActiveMissionWaypoints(const QVector<domain::navigation::GeoPoint>& waypoints);
  void clearActiveMissionWaypoints();
  void setSelectedAsset(const models::AssetLink& asset);
  void clearSelectedAsset();
  void setPlotModeEnabled(bool enabled);

signals:
  void waypointPlotted(double latitude, double longitude);
  void plotModeChanged(bool enabled);

private:
  void onWaypointPlotted(double latitude, double longitude);
  void onGotoTargetMoved(const QString& assetId, double latitude, double longitude);
  void onGotoTargetCleared(const QString& assetId);

private:
  widgets::MapWidget* mapWidget_ = nullptr;
  std::optional<models::AssetLink> selectedAsset_;
  QHash<QString, domain::navigation::GeoPoint> gotoTargetStates_;
};

} // namespace e2c::ui::panels
