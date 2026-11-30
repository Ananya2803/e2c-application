#include "ui/panels/MapWorkspacePanel.h"

#include "domain/navigation/GeoMath.h"
#include "ui/models/FleetListModel.h"
#include "ui/theme/UiTokens.h"

#include <cmath>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#ifdef E2C_ENABLE_MAP_3D
#include <QButtonGroup>
#include <QFrame>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QToolButton>
#endif

namespace e2c::ui::panels {

namespace {

// Mirrors a 2D map call onto the 3D view; compiles away when the 3D view is configured out.
#ifdef E2C_ENABLE_MAP_3D
#define E2C_MAP3D(call)                                                                            \
  do {                                                                                             \
    if (map3d_ != nullptr) {                                                                       \
      map3d_->call;                                                                                \
    }                                                                                              \
  } while (false)
#else
#define E2C_MAP3D(call)                                                                            \
  do {                                                                                             \
  } while (false)
#endif

bool isValidLatitude(double latitude) {
  return std::isfinite(latitude) && latitude >= -90.0 && latitude <= 90.0;
}

bool isValidLongitude(double longitude) {
  return std::isfinite(longitude) && longitude >= -180.0 && longitude <= 180.0;
}

bool isValidMissionWaypoint(const domain::navigation::GeoPoint& waypoint) {
  return isValidLatitude(waypoint.latitude) && isValidLongitude(waypoint.longitude) &&
         std::isfinite(waypoint.altitudeMeters);
}

QVector<domain::navigation::GeoPoint>
validatedMissionWaypoints(const QVector<domain::navigation::GeoPoint>& waypoints) {
  QVector<domain::navigation::GeoPoint> validWaypoints;
  validWaypoints.reserve(waypoints.size());

  for (const auto& waypoint : waypoints) {
    if (!isValidMissionWaypoint(waypoint)) {
      continue;
    }

    validWaypoints.append(waypoint);
  }

  return validWaypoints;
}

} // namespace

MapWorkspacePanel::MapWorkspacePanel(QWidget* parent) : QWidget(parent) {
  setMinimumWidth(kMinimumWidth);

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(theme::kZeroSpacing);

  mapWidget_ = new widgets::MapWidget(this);
  connect(mapWidget_, &widgets::MapWidget::waypointPlotted, this,
          &MapWorkspacePanel::onWaypointPlotted);
  connect(mapWidget_, &widgets::MapWidget::gotoTargetMoved, this,
          &MapWorkspacePanel::onGotoTargetMoved);
  connect(mapWidget_, &widgets::MapWidget::gotoTargetCleared, this,
          &MapWorkspacePanel::onGotoTargetCleared);
  connect(mapWidget_, &widgets::MapWidget::plotModeChanged, this,
          &MapWorkspacePanel::plotModeChanged);
#ifdef E2C_ENABLE_MAP_3D
  mapStack_ = new QStackedWidget(this);
  mapStack_->addWidget(mapWidget_);
  map3d_ = new widgets::Map3DWidget(mapStack_);
  mapStack_->addWidget(map3d_);
  layout->addWidget(mapStack_, 1);

  // A 2D | 3D segmented switch floating over the map's top-right corner.
  viewToggle_ = new QFrame(this);
  viewToggle_->setObjectName("mapViewToggle");
  viewToggle_->setStyleSheet(
      "#mapViewToggle { background: rgba(22, 27, 34, 230); border: 1px solid #3d444d;"
      " border-radius: 7px; }"
      "#mapViewToggle QToolButton { color: #8b949e; background: transparent; border: none;"
      " border-radius: 5px; padding: 5px 12px; font-weight: 600; }"
      "#mapViewToggle QToolButton:hover { color: #e6edf3; }"
      "#mapViewToggle QToolButton:checked { color: #0b1720; background: #38bdf8; }");
  auto* toggleLayout = new QHBoxLayout(viewToggle_);
  toggleLayout->setContentsMargins(3, 3, 3, 3);
  toggleLayout->setSpacing(2);
  auto* group = new QButtonGroup(viewToggle_);
  for (const bool is3D : {false, true}) {
    auto* button = new QToolButton(viewToggle_);
    button->setObjectName(is3D ? "mapView3DButton" : "mapView2DButton");
    button->setText(is3D ? "3D" : "2D");
    button->setToolTip(is3D ? "3D view: terrain, buildings and asset altitude"
                            : "2D map: planning and plotting");
    button->setCheckable(true);
    button->setChecked(!is3D);
    button->setCursor(Qt::PointingHandCursor);
    group->addButton(button);
    toggleLayout->addWidget(button);
    connect(button, &QToolButton::clicked, this, [this, is3D]() { show3D(is3D); });
  }
  viewToggle_->adjustSize();
  viewToggle_->raise();
#else
  layout->addWidget(mapWidget_, 1);
#endif
}

#ifdef E2C_ENABLE_MAP_3D
void MapWorkspacePanel::show3D(bool enabled) {
  mapStack_->setCurrentWidget(enabled ? static_cast<QWidget*>(map3d_) : mapWidget_);
  if (auto* button =
          viewToggle_->findChild<QToolButton*>(enabled ? "mapView3DButton" : "mapView2DButton")) {
    button->setChecked(true);
  }
  viewToggle_->raise();
}

void MapWorkspacePanel::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  constexpr int kOverlayMargin = 8;
  viewToggle_->move(width() - viewToggle_->width() - kOverlayMargin, kOverlayMargin);
  viewToggle_->raise();
}
#endif

void MapWorkspacePanel::setFleetModel(const models::FleetListModel* model,
                                      QItemSelectionModel* selectionModel) {
  if (fleetModel_ != nullptr) {
    disconnect(fleetModel_, nullptr, this, nullptr);
  }
  if (selectionModel_ != nullptr) {
    disconnect(selectionModel_, nullptr, this, nullptr);
  }
  fleetModel_ = model;
  selectionModel_ = selectionModel;
  if (model == nullptr) {
    return;
  }

  connect(model, &QAbstractItemModel::rowsAboutToBeRemoved, this,
          [this](const QModelIndex&, int first, int last) {
            for (int row = first; row <= last; ++row) {
              if (const auto asset = fleetModel_->assetAt(row); asset.has_value()) {
                removeAsset(*asset);
              }
            }
          });
  if (selectionModel == nullptr) {
    return;
  }
  connect(selectionModel, &QItemSelectionModel::selectionChanged, this,
          &MapWorkspacePanel::followSelectedAsset);
  connect(
      model, &QAbstractItemModel::dataChanged, this,
      [this](const QModelIndex& topLeft, const QModelIndex& bottomRight, const QList<int>& roles) {
        if (!roles.isEmpty() && !roles.contains(models::FleetListModel::AssetLinkRole)) {
          return;
        }
        const auto selectedRows = selectionModel_->selectedRows();
        if (!selectedRows.isEmpty() && selectedRows.constFirst().row() >= topLeft.row() &&
            selectedRows.constFirst().row() <= bottomRight.row()) {
          followSelectedAsset();
        }
      });
}

void MapWorkspacePanel::followSelectedAsset() {
  // Only a selected asset is followed: an empty selection (an operator deselect, or the moment a
  // removed row leaves it before the roster selects its neighbour) keeps the active asset.
  if (const auto asset = models::selectedFleetAsset(selectionModel_); asset.has_value()) {
    setSelectedAsset(*asset);
  }
}

void MapWorkspacePanel::setAssetLocation(const models::AssetLink& asset, double latitude,
                                         double longitude, std::optional<double> headingDeg,
                                         std::optional<double> altitudeMeters) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  longitude = domain::navigation::normalizedLongitudeDegrees(longitude);

  if (!isValidLatitude(latitude) || !isValidLongitude(longitude)) {
    return;
  }

  mapWidget_->setAssetLocation(asset.id, asset.callsign, latitude, longitude, headingDeg,
                               asset.assetTypeId);
  E2C_MAP3D(setAssetLocation(asset.id, asset.callsign, latitude, longitude, altitudeMeters,
                             headingDeg, asset.assetTypeId));
}

void MapWorkspacePanel::removeAsset(const models::AssetLink& asset) {
  if (asset.id.isEmpty()) {
    return;
  }

  gotoTargetStates_.remove(asset.id);
  if (selectedAsset_.has_value() && selectedAsset_->id == asset.id) {
    selectedAsset_.reset();
  }

  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->removeAsset(asset.id);
  E2C_MAP3D(removeAsset(asset.id));
}

void MapWorkspacePanel::setAssetHomeLocation(const models::AssetLink& asset, double latitude,
                                             double longitude) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  longitude = domain::navigation::normalizedLongitudeDegrees(longitude);

  if (!isValidLatitude(latitude) || !isValidLongitude(longitude)) {
    return;
  }

  const QString markerLabel = asset.callsign.trimmed().isEmpty() ? asset.id : asset.callsign;
  mapWidget_->setAssetHomeLocation(asset.id, markerLabel, latitude, longitude);
  E2C_MAP3D(setAssetHomeLocation(asset.id, markerLabel, latitude, longitude));
}

void MapWorkspacePanel::clearAssetHomeLocation(const models::AssetLink& asset) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  mapWidget_->clearAssetHomeLocation(asset.id);
  E2C_MAP3D(clearAssetHomeLocation(asset.id));
}

void MapWorkspacePanel::setAssetGotoTarget(const models::AssetLink& asset, double latitude,
                                           double longitude) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  if (!isValidLatitude(latitude) || !isValidLongitude(longitude)) {
    return;
  }

  const QString markerLabel = asset.callsign.trimmed().isEmpty() ? asset.id : asset.callsign;
  gotoTargetStates_.insert(asset.id, {latitude, longitude, 0.0});
  mapWidget_->setAssetGotoTarget(asset.id, markerLabel, latitude, longitude);
}

void MapWorkspacePanel::clearAssetGotoTarget(const models::AssetLink& asset) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  gotoTargetStates_.remove(asset.id);
  mapWidget_->clearAssetGotoTarget(asset.id);
}

std::optional<domain::navigation::GeoPoint>
MapWorkspacePanel::assetGotoTarget(const models::AssetLink& asset) const {
  if (asset.id.isEmpty() || !gotoTargetStates_.contains(asset.id)) {
    return std::nullopt;
  }

  return gotoTargetStates_.value(asset.id);
}

void MapWorkspacePanel::setSwarmDestination(const QString& groupId, const QString& label,
                                            double latitude, double longitude,
                                            const QStringList& memberAssetIds) {
  if (mapWidget_ == nullptr || groupId.isEmpty() || !isValidLatitude(latitude) ||
      !isValidLongitude(longitude)) {
    return;
  }
  mapWidget_->setSwarmDestination(groupId, label, latitude, longitude, memberAssetIds);
}

void MapWorkspacePanel::clearSwarmDestination(const QString& groupId) {
  if (mapWidget_ != nullptr) {
    mapWidget_->clearSwarmDestination(groupId);
  }
}

void MapWorkspacePanel::setMissionDraftWaypoints(
    const QVector<domain::navigation::GeoPoint>& waypoints) {
  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->setMissionDraftWaypoints(validatedMissionWaypoints(waypoints));
}

void MapWorkspacePanel::clearMissionDraftWaypoints() {
  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->clearMissionDraftWaypoints();
}

void MapWorkspacePanel::setActiveMissionWaypoints(
    const QVector<domain::navigation::GeoPoint>& waypoints) {
  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->setActiveMissionWaypoints(validatedMissionWaypoints(waypoints));
  E2C_MAP3D(setActiveMissionWaypoints(validatedMissionWaypoints(waypoints)));
}

void MapWorkspacePanel::clearActiveMissionWaypoints() {
  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->clearActiveMissionWaypoints();
  E2C_MAP3D(setActiveMissionWaypoints({}));
}

void MapWorkspacePanel::setSelectedAsset(const models::AssetLink& asset) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  selectedAsset_ = asset;
  mapWidget_->setActiveAsset(asset.id);
  E2C_MAP3D(setActiveAsset(asset.id));
}

void MapWorkspacePanel::clearSelectedAsset() {
  selectedAsset_.reset();

  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->clearActiveAsset();
  E2C_MAP3D(setActiveAsset({}));
}

void MapWorkspacePanel::setPlotModeEnabled(bool enabled) {
  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->setPlotModeEnabled(enabled);
#ifdef E2C_ENABLE_MAP_3D
  // Plotting happens on the 2D map; bring it forward so the click lands somewhere visible.
  if (enabled) {
    show3D(false);
  }
#endif
}

void MapWorkspacePanel::onWaypointPlotted(double latitude, double longitude) {
  emit waypointPlotted(latitude, longitude);
}

void MapWorkspacePanel::onGotoTargetMoved(const QString& assetId, double latitude,
                                          double longitude) {
  if (assetId.isEmpty()) {
    return;
  }

  if (!isValidLatitude(latitude) || !isValidLongitude(longitude)) {
    return;
  }

  gotoTargetStates_.insert(assetId, {latitude, longitude, 0.0});
}

void MapWorkspacePanel::onGotoTargetCleared(const QString& assetId) {
  if (assetId.isEmpty()) {
    return;
  }

  gotoTargetStates_.remove(assetId);
}

} // namespace e2c::ui::panels
