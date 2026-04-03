#pragma once

#include <QHash>
#include <QString>
#include <QWebEngineView>

class QWebChannel;

namespace e2c::ui::widgets {

class MapWidget : public QWebEngineView {
  Q_OBJECT

public:
  explicit MapWidget(QWidget* parent = nullptr);

  void setAssetLocation(const QString& assetId, const QString& callsign, double latitude,
                        double longitude);
  void setActiveAsset(const QString& assetId);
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
  void syncAssetLocation(const QString& assetId);
  void syncAllAssetLocations();
  void syncActiveAsset();
  bool runMapScript(const QString& script);

  struct AssetMarkerState {
    QString callsign;
    double latitude = 0.0;
    double longitude = 0.0;
  };

  QWebChannel* webChannel_ = nullptr;
  QHash<QString, AssetMarkerState> assetMarkerStates_;
  QString activeAssetId_;
  double latitude_ = 0.0;
  double longitude_ = 0.0;
  bool mapReady_ = false;
};

} // namespace e2c::ui::widgets
