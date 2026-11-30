#pragma once

#include "domain/navigation/GeoPoint.h"
#include "ui/widgets/MapLoadRetryPolicy.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWebEngineView>

#include <optional>

class QTimer;
class QWebChannel;

namespace e2c::ui::widgets {

class MapWidget : public QWebEngineView {
  Q_OBJECT

public:
  explicit MapWidget(QWidget* parent = nullptr);

  // `assetType` (uav, usv, uuv) picks the vehicle silhouette drawn for the asset.
  void setAssetLocation(const QString& assetId, const QString& callsign, double latitude,
                        double longitude, std::optional<double> headingDeg = std::nullopt,
                        const QString& assetType = {});
  void removeAsset(const QString& assetId);
  void setAssetHomeLocation(const QString& assetId, const QString& callsign, double latitude,
                            double longitude);
  void clearAssetHomeLocation(const QString& assetId);
  void setAssetGotoTarget(const QString& assetId, const QString& callsign, double latitude,
                          double longitude);
  void clearAssetGotoTarget(const QString& assetId);
  void setSwarmDestination(const QString& groupId, const QString& label, double latitude,
                           double longitude, const QStringList& memberAssetIds);
  void clearSwarmDestination(const QString& groupId);
  void setMissionDraftWaypoints(const QVector<domain::navigation::GeoPoint>& waypoints);
  void clearMissionDraftWaypoints();
  void setActiveMissionWaypoints(const QVector<domain::navigation::GeoPoint>& waypoints);
  void clearActiveMissionWaypoints();
  void setActiveAsset(const QString& assetId);
  void clearActiveAsset();
  void setPlotModeEnabled(bool enabled);
  void zoomIn();
  void zoomOut();

signals:
  void waypointPlotted(double latitude, double longitude);
  void gotoTargetMoved(const QString& assetId, double latitude, double longitude);
  void gotoTargetCleared(const QString& assetId);
  void plotModeChanged(bool enabled);

public:
  Q_INVOKABLE void onWaypointPlotted(double latitude, double longitude);
  Q_INVOKABLE void onGotoTargetMoved(const QString& assetId, double latitude, double longitude);
  Q_INVOKABLE void onGotoTargetCleared(const QString& assetId);
  Q_INVOKABLE void onPlotModeChanged(bool enabled);

private:
  void initializeMap();
  void syncAssetLocation(const QString& assetId);
  void syncAllAssetLocations();
  void upsertReferenceMarker(const QString& kind, const QString& id, const QString& label,
                             double latitude, double longitude,
                             const QStringList& memberAssetIds = {});
  void clearReferenceMarker(const QString& kind, const QString& id);
  void syncReferenceMarker(const QString& key);
  void syncAllReferenceMarkers();
  void syncMissionDraftWaypoints();
  void syncActiveMissionWaypoints();
  void syncPlotModeEnabled();
  void syncActiveAsset();
  void onMapInitialized();
  void scheduleReloadRetry();
  bool runMapScript(const QString& script);

  struct AssetMarkerState {
    QString callsign;
    double latitude = 0.0;
    double longitude = 0.0;
    std::optional<double> headingDeg;
    QString assetType;
  };

  struct ReferenceMarkerState {
    QString kind;
    QString id;
    QString label;
    double latitude = 0.0;
    double longitude = 0.0;
    QStringList memberAssetIds;
  };

  QWebChannel* webChannel_ = nullptr;
  QHash<QString, AssetMarkerState> assetMarkerStates_;
  QHash<QString, ReferenceMarkerState> referenceMarkerStates_;
  QVector<domain::navigation::GeoPoint> missionDraftWaypoints_;
  QVector<domain::navigation::GeoPoint> activeMissionWaypoints_;
  QString activeAssetId_;
  bool hasActiveAsset_ = false;
  bool plotModeEnabled_ = false;
  bool suppressAutoSelectOnce_ = false;
  double latitude_ = 0.0;
  double longitude_ = 0.0;
  bool mapReady_ = false;
  MapLoadRetryPolicy retryPolicy_;
  QTimer* retryTimer_ = nullptr;
};

} // namespace e2c::ui::widgets
