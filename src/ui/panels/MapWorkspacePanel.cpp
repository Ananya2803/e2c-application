#include "ui/panels/MapWorkspacePanel.h"

#include "ui/theme/UiTokens.h"

#include <cmath>
#include <QHBoxLayout>

namespace e2c::ui::panels {

MapWorkspacePanel::MapWorkspacePanel(QWidget* parent) : QWidget(parent) {
  setMinimumWidth(500);

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(theme::kZeroSpacing);

  mapWidget_ = new widgets::MapWidget(this);
  connect(mapWidget_, &widgets::MapWidget::waypointPlotted, this,
          &MapWorkspacePanel::onWaypointPlotted);
  layout->addWidget(mapWidget_, 1);
}

void MapWorkspacePanel::setAssetLocation(const models::AssetLink& asset, double latitude,
                                         double longitude) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  if (!std::isfinite(latitude) || !std::isfinite(longitude) || latitude < -90.0 ||
      latitude > 90.0 || longitude < -180.0 || longitude > 180.0) {
    return;
  }

  mapWidget_->setAssetLocation(asset.id, asset.callsign, latitude, longitude);
}

void MapWorkspacePanel::setAssetHomeLocation(const models::AssetLink& asset, double latitude,
                                             double longitude) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  if (!std::isfinite(latitude) || !std::isfinite(longitude) || latitude < -90.0 ||
      latitude > 90.0 || longitude < -180.0 || longitude > 180.0) {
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

  if (!std::isfinite(latitude) || !std::isfinite(longitude) || latitude < -90.0 ||
      latitude > 90.0 || longitude < -180.0 || longitude > 180.0) {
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

void MapWorkspacePanel::setSelectedAsset(const models::AssetLink& asset) {
  if (mapWidget_ == nullptr || asset.id.isEmpty()) {
    return;
  }

  selectedAsset_ = asset;
  mapWidget_->setActiveAsset(asset.id);
}

void MapWorkspacePanel::clearPlotPoints() {
  if (!selectedAsset_.has_value()) {
    return;
  }

  clearAssetGotoTarget(*selectedAsset_);
  plottedWaypoints_.clear();
}

const std::vector<domain::navigation::GeoPoint>& MapWorkspacePanel::plottedWaypoints() const {
  return plottedWaypoints_;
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

} // namespace e2c::ui::panels
