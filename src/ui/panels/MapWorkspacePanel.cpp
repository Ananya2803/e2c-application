#include "ui/panels/MapWorkspacePanel.h"

#include "ui/theme/UiTokens.h"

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

void MapWorkspacePanel::setAssetLocation(double latitude, double longitude) {
  if (mapWidget_ == nullptr) {
    return;
  }

  mapWidget_->centerOn(latitude, longitude);
}

void MapWorkspacePanel::clearPlotPoints() {
  if (mapWidget_ == nullptr) {
    return;
  }

  if (!mapWidget_->clearPlotPoints()) {
    return;
  }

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
  plottedWaypoints_.push_back({latitude, longitude, 0.0});
  emit waypointPlotted(latitude, longitude);
}

} // namespace e2c::ui::panels
