#include "ui/panels/MapWorkspacePanel.h"

#include "domain/navigation/GeoMath.h"
#include "ui/models/FleetListModel.h"
#include "ui/theme/UiTokens.h"

#include <cmath>
#include <QHBoxLayout>
#include <QItemSelectionModel>

namespace e2c::ui::panels {

namespace {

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
  layout->addWidget(mapWidget_, 1);
}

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
                                         double longitude, std::optional<double> headingDeg) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  longitude = domain::navigation::normalizedLongitudeDegrees(longitude);

  if (!isValidLatitude(latitude) || !isValidLongitude(longitude)) {
    return;
  }

  mapWidget_->setAssetLocation(asset.id, asset.callsign, latitude, longitude, headingDeg);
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
}

void MapWorkspacePanel::clearAssetHomeLocation(const models::AssetLink& asset) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  mapWidget_->clearAssetHomeLocation(asset.id);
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
}

void MapWorkspacePanel::clearActiveMissionWaypoints() {
  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->clearActiveMissionWaypoints();
}

void MapWorkspacePanel::setSelectedAsset(const models::AssetLink& asset) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  selectedAsset_ = asset;
  mapWidget_->setActiveAsset(asset.id);
}

void MapWorkspacePanel::clearSelectedAsset() {
  selectedAsset_.reset();

  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->clearActiveAsset();
}

void MapWorkspacePanel::setPlotModeEnabled(bool enabled) {
  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->setPlotModeEnabled(enabled);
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
