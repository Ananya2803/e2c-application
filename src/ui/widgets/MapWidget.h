#pragma once

#include <QWebEngineView>

class QWebChannel;

namespace e2c::ui::widgets {

class MapWidget : public QWebEngineView {
  Q_OBJECT

public:
  explicit MapWidget(QWidget* parent = nullptr);

  void centerOn(double latitude, double longitude);
  bool clearPlotPoints();
  void setPlotModeEnabled(bool enabled);
  void zoomIn();
  void zoomOut();

signals:
  void waypointPlotted(double latitude, double longitude);

public:
  Q_INVOKABLE void onWaypointPlotted(double latitude, double longitude);

private:
  void initializeMap();
  void syncAssetLocation();
  bool runMapScript(const QString& script);

  QWebChannel* webChannel_ = nullptr;
  double latitude_ = 0.0;
  double longitude_ = 0.0;
  bool mapReady_ = false;
};

} // namespace e2c::ui::widgets
