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

void MapWorkspacePanel::clearPlotPoints() {
  plottedWaypoints_.clear();

  if (mapWidget_ != nullptr) {
    mapWidget_->clearPlotPoints();
  }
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
