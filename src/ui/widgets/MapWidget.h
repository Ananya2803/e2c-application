#pragma once

#include "domain/navigation/GeoPoint.h"

#include <QHash>
#include <QString>
#include <QVector>
#include <QWebEngineView>

#include <optional>

class QWebChannel;

namespace e2c::ui::widgets {

class MapWidget : public QWebEngineView {
  Q_OBJECT

public:
  explicit MapWidget(QWidget* parent = nullptr);

  void setAssetLocation(const QString& assetId, const QString& callsign, double latitude,
                        double longitude, std::optional<double> headingDeg = std::nullopt);
  void removeAsset(const QString& assetId);
  void setAssetHomeLocation(const QString& assetId, const QString& callsign, double latitude,
                            double longitude);
  void clearAssetHomeLocation(const QString& assetId);
  void setAssetGotoTarget(const QString& assetId, const QString& callsign, double latitude,
                          double longitude);
  void clearAssetGotoTarget(const QString& assetId);
  void setSwarmDestination(const QString& groupId, const QString& label, double latitude,
                           double longitude);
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
  void syncAssetHomeLocation(const QString& assetId);
  void syncAllAssetHomeLocations();
  void syncAssetGotoTarget(const QString& assetId);
  void syncAllAssetGotoTargets();
  void syncSwarmDestination(const QString& groupId);
  void syncAllSwarmDestinations();
  void syncMissionDraftWaypoints();
  void syncActiveMissionWaypoints();
  void syncPlotModeEnabled();
  void syncActiveAsset();
  bool runMapScript(const QString& script);

  struct AssetMarkerState {
    QString callsign;
    double latitude = 0.0;
    double longitude = 0.0;
    std::optional<double> headingDeg;
  };

  struct HomeMarkerState {
    QString callsign;
    double latitude = 0.0;
    double longitude = 0.0;
  };

  struct GotoTargetState {
    QString callsign;
    double latitude = 0.0;
    double longitude = 0.0;
  };

  struct SwarmDestinationState {
    QString label;
    double latitude = 0.0;
    double longitude = 0.0;
  };

  QWebChannel* webChannel_ = nullptr;
  QHash<QString, AssetMarkerState> assetMarkerStates_;
  QHash<QString, HomeMarkerState> homeMarkerStates_;
  QHash<QString, GotoTargetState> gotoTargetStates_;
  QHash<QString, SwarmDestinationState> swarmDestinationStates_;
  QVector<domain::navigation::GeoPoint> missionDraftWaypoints_;
  QVector<domain::navigation::GeoPoint> activeMissionWaypoints_;
  QString activeAssetId_;
  bool hasActiveAsset_ = false;
  bool plotModeEnabled_ = false;
  bool suppressAutoSelectOnce_ = false;
  double latitude_ = 0.0;
  double longitude_ = 0.0;
  bool mapReady_ = false;
};

} // namespace e2c::ui::widgets
