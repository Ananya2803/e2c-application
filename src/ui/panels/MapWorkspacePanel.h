#pragma once

#include "domain/navigation/GeoPoint.h"
#include "ui/models/AssetLink.h"
#include "ui/widgets/MapWidget.h"
#ifdef E2C_ENABLE_MAP_3D
#include "ui/widgets/Map3DWidget.h"
#endif

#include <QWidget>
#include <QHash>
#include <QPointer>
#include <QVector>
#include <optional>

class QItemSelectionModel;
class QFrame;
class QStackedWidget;

namespace e2c::ui::models {
class FleetListModel;
} // namespace e2c::ui::models

namespace e2c::ui::panels {

class MapWorkspacePanel : public QWidget {
  Q_OBJECT

public:
  explicit MapWorkspacePanel(QWidget* parent = nullptr);

  // Narrowest the map may get before the window stops shrinking.
  static constexpr int kMinimumWidth = 360;

  // Follows the fleet: removed assets leave the map, and the asset selected in `selectionModel`
  // (a selection model over `model`) becomes the active asset. Clearing the selection keeps the
  // last active asset, as the map always has. Neither object is owned.
  void setFleetModel(const models::FleetListModel* model, QItemSelectionModel* selectionModel);

  // `altitudeMeters` (home-relative) only places the asset in the 3D view.
  void setAssetLocation(const models::AssetLink& asset, double latitude, double longitude,
                        std::optional<double> headingDeg = std::nullopt,
                        std::optional<double> altitudeMeters = std::nullopt);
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
  void followSelectedAsset();
#ifdef E2C_ENABLE_MAP_3D
  void show3D(bool enabled);
  void resizeEvent(QResizeEvent* event) override;

  QStackedWidget* mapStack_ = nullptr;
  widgets::Map3DWidget* map3d_ = nullptr;
  QFrame* viewToggle_ = nullptr;
#endif

  widgets::MapWidget* mapWidget_ = nullptr;
  QPointer<const models::FleetListModel> fleetModel_;
  QPointer<QItemSelectionModel> selectionModel_;
  std::optional<models::AssetLink> selectedAsset_;
  QHash<QString, domain::navigation::GeoPoint> gotoTargetStates_;
};

} // namespace e2c::ui::panels
