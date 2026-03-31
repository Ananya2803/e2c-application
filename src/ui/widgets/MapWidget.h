#pragma once

#include <QWebEngineView>

namespace e2c::ui::widgets {

class MapWidget : public QWebEngineView {
public:
  explicit MapWidget(QWidget* parent = nullptr);

  void centerOn(double latitude, double longitude);
  void zoomIn();
  void zoomOut();

private:
  void initializeMap();
  void syncAssetLocation();
  void runMapScript(const QString& script);

  double latitude_ = 0.0;
  double longitude_ = 0.0;
  bool mapReady_ = false;
};

} // namespace e2c::ui::widgets
