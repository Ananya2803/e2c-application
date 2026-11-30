#pragma once

#include "domain/navigation/GeoPoint.h"

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWebEngineView>

#include <optional>

class QTimer;

namespace e2c::ui::widgets {

// Read-only 3D situational view (CesiumJS): terrain, 3D buildings, and each asset drawn at its
// altitude with a drop line to the ground. The page loads the first time the widget is shown,
// and the widget keeps the latest state so the page can be (re)filled at any time.
class Map3DWidget : public QWebEngineView {
  Q_OBJECT

public:
  explicit Map3DWidget(QWidget* parent = nullptr);

  // `altitudeMeters` is height above the ground under the asset (home-relative altitude).
  void setAssetLocation(const QString& assetId, const QString& callsign, double latitude,
                        double longitude, std::optional<double> altitudeMeters,
                        std::optional<double> headingDeg, const QString& assetType);
  void removeAsset(const QString& assetId);
  void setAssetHomeLocation(const QString& assetId, const QString& label, double latitude,
                            double longitude);
  void clearAssetHomeLocation(const QString& assetId);
  void setActiveMissionWaypoints(const QVector<domain::navigation::GeoPoint>& waypoints);
  void setActiveAsset(const QString& assetId);

  // The Cesium ion access token from the first readable, non-empty file in `candidatePaths`.
  static QString readIonToken(const QStringList& candidatePaths);

protected:
  void showEvent(QShowEvent* event) override;

private:
  void schedulePush();
  void pushState();

  QMap<QString, QJsonObject> assets_;
  QMap<QString, QJsonObject> homes_;
  QVector<domain::navigation::GeoPoint> mission_;
  QString activeAssetId_;
  QTimer* pushTimer_ = nullptr;
  bool pageRequested_ = false;
  bool pageReady_ = false;
};

} // namespace e2c::ui::widgets
