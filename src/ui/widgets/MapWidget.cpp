#include "ui/widgets/MapWidget.h"

#include "domain/navigation/GeoMath.h"

#include <cmath>
#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QWebChannel>
#include <QWebEngineSettings>
#include <QString>
#include <QTimer>

namespace e2c::ui::widgets {

namespace {

constexpr double kDefaultLatitude = 14.7611;
constexpr double kDefaultLongitude = 74.1189;
constexpr int kDefaultZoom = 10;
constexpr auto kMapBaseUrl = "https://cdn.jsdelivr.net/";

QString toJsStringLiteral(const QString& value) {
  const QString jsonArrayLiteral =
      QString::fromUtf8(QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact));
  return jsonArrayLiteral.mid(1, jsonArrayLiteral.size() - 2);
}

QString buildMapHtml(double latitude, double longitude) {
  // The page lives in a resource file because MSVC rejects string literals longer than ~16 KB
  // (error C2026), and this page is several times that.
  QFile page(QStringLiteral(":/resources/map/map.html"));
  if (!page.open(QIODevice::ReadOnly)) {
    qWarning() << "MapWidget: cannot open" << page.fileName();
    return QString();
  }

  return QString::fromUtf8(page.readAll())
      .arg(latitude, 0, 'f', 6)
      .arg(longitude, 0, 'f', 6)
      .arg(kDefaultZoom)
      .arg(domain::navigation::kEarthRadiusMeters, 0, 'f', 1);
}

} // namespace

MapWidget::MapWidget(QWidget* parent)
    : QWebEngineView(parent), latitude_(kDefaultLatitude), longitude_(kDefaultLongitude) {
  settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
  webChannel_ = new QWebChannel(page());
  webChannel_->registerObject(QStringLiteral("mapWidgetBridge"), this);
  page()->setWebChannel(webChannel_);

  // Child of this widget, so a pending retry can never fire after destruction. Single-shot, so at
  // most one retry is pending at a time.
  retryTimer_ = new QTimer(this);
  retryTimer_->setSingleShot(true);
  connect(retryTimer_, &QTimer::timeout, this, [this]() { initializeMap(); });

  connect(this, &QWebEngineView::loadFinished, this, [this](bool ok) {
    mapReady_ = false;
    if (!ok) {
      scheduleReloadRetry();
      return;
    }
    // loadFinished only reflects the main frame; a failed Leaflet fetch still reports ok.
    // Confirm the page script actually finished initialising before treating the map as ready.
    QPointer<MapWidget> self(this);
    page()->runJavaScript(QStringLiteral("window.e2cMapReady === true"),
                          [self](const QVariant& result) {
                            if (!self) {
                              return;
                            }
                            if (!result.toBool()) {
                              self->scheduleReloadRetry();
                              return;
                            }
                            self->onMapInitialized();
                          });
  });

  initializeMap();
}

void MapWidget::setAssetLocation(const QString& assetId, const QString& callsign, double latitude,
                                 double longitude, std::optional<double> headingDeg,
                                 const QString& assetType) {
  if (assetId.isEmpty()) {
    return;
  }

  assetMarkerStates_[assetId] =
      AssetMarkerState{callsign, latitude, longitude, headingDeg, assetType};

  bool claimedActiveAsset = false;
  if (!hasActiveAsset_ && !suppressAutoSelectOnce_) {
    activeAssetId_ = assetId;
    hasActiveAsset_ = true;
    suppressAutoSelectOnce_ = false;
    claimedActiveAsset = true;
  }

  if (claimedActiveAsset || assetId == activeAssetId_) {
    latitude_ = latitude;
    longitude_ = longitude;
  }

  if (mapReady_) {
    syncAssetLocation(assetId);
  }
}

void MapWidget::removeAsset(const QString& assetId) {
  if (assetId.isEmpty()) {
    return;
  }

  assetMarkerStates_.remove(assetId);
  referenceMarkerStates_.remove(QStringLiteral("home:") + assetId);
  referenceMarkerStates_.remove(QStringLiteral("goto:") + assetId);
  if (activeAssetId_ == assetId) {
    activeAssetId_.clear();
    hasActiveAsset_ = false;
  }

  if (mapReady_) {
    runMapScript(QStringLiteral("window.removeAsset(%1);").arg(toJsStringLiteral(assetId)));
  }
}

void MapWidget::setAssetHomeLocation(const QString& assetId, const QString& callsign,
                                     double latitude, double longitude) {
  if (assetId.isEmpty()) {
    return;
  }

  upsertReferenceMarker("home", assetId, callsign, latitude, longitude);
}

void MapWidget::clearAssetHomeLocation(const QString& assetId) {
  if (assetId.isEmpty()) {
    return;
  }

  clearReferenceMarker("home", assetId);
}

void MapWidget::setAssetGotoTarget(const QString& assetId, const QString& callsign, double latitude,
                                   double longitude) {
  if (assetId.isEmpty()) {
    return;
  }

  upsertReferenceMarker("goto", assetId, callsign, latitude, longitude);
}

void MapWidget::clearAssetGotoTarget(const QString& assetId) {
  if (assetId.isEmpty()) {
    return;
  }

  clearReferenceMarker("goto", assetId);
}

void MapWidget::setSwarmDestination(const QString& groupId, const QString& label, double latitude,
                                    double longitude, const QStringList& memberAssetIds) {
  if (groupId.isEmpty()) {
    return;
  }
  upsertReferenceMarker("swarm", groupId, label, latitude, longitude, memberAssetIds);
}

void MapWidget::clearSwarmDestination(const QString& groupId) {
  clearReferenceMarker("swarm", groupId);
}

void MapWidget::setMissionDraftWaypoints(const QVector<domain::navigation::GeoPoint>& waypoints) {
  missionDraftWaypoints_ = waypoints;
  if (mapReady_) {
    syncMissionDraftWaypoints();
  }
}

void MapWidget::clearMissionDraftWaypoints() {
  missionDraftWaypoints_.clear();
  if (mapReady_) {
    runMapScript(QStringLiteral("window.clearMissionDraftRoute();"));
  }
}

void MapWidget::setActiveMissionWaypoints(const QVector<domain::navigation::GeoPoint>& waypoints) {
  activeMissionWaypoints_ = waypoints;
  if (mapReady_) {
    syncActiveMissionWaypoints();
  }
}

void MapWidget::clearActiveMissionWaypoints() {
  activeMissionWaypoints_.clear();
  if (mapReady_) {
    runMapScript(QStringLiteral("window.clearActiveMissionRoute();"));
  }
}

void MapWidget::setActiveAsset(const QString& assetId) {
  if (assetId.isEmpty()) {
    clearActiveAsset();
    return;
  }

  activeAssetId_ = assetId;
  hasActiveAsset_ = true;
  suppressAutoSelectOnce_ = false;

  if (assetMarkerStates_.contains(assetId)) {
    const auto& markerState = assetMarkerStates_[assetId];
    latitude_ = markerState.latitude;
    longitude_ = markerState.longitude;
  }

  if (mapReady_) {
    syncActiveAsset();
  }
}

void MapWidget::clearActiveAsset() {
  activeAssetId_.clear();
  hasActiveAsset_ = false;
  suppressAutoSelectOnce_ = true;

  if (mapReady_) {
    runMapScript(QStringLiteral("window.clearActiveAsset();"));
  }
}

void MapWidget::upsertReferenceMarker(const QString& kind, const QString& id, const QString& label,
                                      double latitude, double longitude,
                                      const QStringList& memberAssetIds) {
  if (kind.isEmpty() || id.isEmpty()) {
    return;
  }
  const QString key = kind + ":" + id;
  referenceMarkerStates_[key] = {kind, id, label, latitude, longitude, memberAssetIds};
  if (mapReady_) {
    syncReferenceMarker(key);
  }
}

void MapWidget::clearReferenceMarker(const QString& kind, const QString& id) {
  const QString key = kind + ":" + id;
  referenceMarkerStates_.remove(key);
  if (mapReady_) {
    const QString payload = QString::fromUtf8(
        QJsonDocument(QJsonObject{{"kind", kind}, {"id", id}}).toJson(QJsonDocument::Compact));
    runMapScript(QStringLiteral("window.clearReferenceMarker(%1);").arg(payload));
  }
}

void MapWidget::syncReferenceMarker(const QString& key) {
  if (!referenceMarkerStates_.contains(key)) {
    return;
  }
  const auto& state = referenceMarkerStates_[key];
  QJsonArray memberAssetIds;
  for (const auto& memberAssetId : state.memberAssetIds) {
    memberAssetIds.append(memberAssetId);
  }
  const QString payload =
      QString::fromUtf8(QJsonDocument(QJsonObject{{"kind", state.kind},
                                                  {"id", state.id},
                                                  {"label", state.label},
                                                  {"latitude", state.latitude},
                                                  {"longitude", state.longitude},
                                                  {"memberAssetIds", memberAssetIds}})
                            .toJson(QJsonDocument::Compact));
  runMapScript(QStringLiteral("window.upsertReferenceMarker(%1);").arg(payload));
}

void MapWidget::syncAllReferenceMarkers() {
  for (auto it = referenceMarkerStates_.cbegin(); it != referenceMarkerStates_.cend(); ++it) {
    syncReferenceMarker(it.key());
  }
}

void MapWidget::setPlotModeEnabled(bool enabled) {
  plotModeEnabled_ = enabled;
  if (mapReady_) {
    syncPlotModeEnabled();
  }
}

void MapWidget::zoomIn() {
  runMapScript(QStringLiteral("window.zoomMapIn();"));
}

void MapWidget::zoomOut() {
  runMapScript(QStringLiteral("window.zoomMapOut();"));
}

void MapWidget::initializeMap() {
  mapReady_ = false;
  setHtml(buildMapHtml(latitude_, longitude_), QUrl(QString::fromUtf8(kMapBaseUrl)));
}

void MapWidget::syncAssetLocation(const QString& assetId) {
  if (!assetMarkerStates_.contains(assetId)) {
    return;
  }

  const auto& markerState = assetMarkerStates_[assetId];
  QJsonObject assetPayload{{"id", assetId},
                           {"callsign", markerState.callsign},
                           {"latitude", markerState.latitude},
                           {"longitude", markerState.longitude},
                           {"assetType", markerState.assetType}};
  assetPayload.insert("heading", markerState.headingDeg.has_value()
                                     ? QJsonValue(*markerState.headingDeg)
                                     : QJsonValue(QJsonValue::Null));
  const QString scriptPayload =
      QString::fromUtf8(QJsonDocument(assetPayload).toJson(QJsonDocument::Compact));
  runMapScript(QStringLiteral("window.upsertAssetLocation(%1);").arg(scriptPayload));
}

void MapWidget::syncAllAssetLocations() {
  for (auto markerStateIt = assetMarkerStates_.cbegin(); markerStateIt != assetMarkerStates_.cend();
       ++markerStateIt) {
    syncAssetLocation(markerStateIt.key());
  }
}

void MapWidget::syncMissionDraftWaypoints() {
  if (missionDraftWaypoints_.isEmpty()) {
    runMapScript(QStringLiteral("window.clearMissionDraftRoute();"));
    return;
  }

  QJsonArray waypointPayload;
  for (const auto& waypoint : missionDraftWaypoints_) {
    waypointPayload.append(
        QJsonObject{{"latitude", waypoint.latitude}, {"longitude", waypoint.longitude}});
  }

  const QString scriptPayload =
      QString::fromUtf8(QJsonDocument(waypointPayload).toJson(QJsonDocument::Compact));
  runMapScript(QStringLiteral("window.setMissionDraftRoute(%1);").arg(scriptPayload));
}

void MapWidget::syncActiveMissionWaypoints() {
  if (activeMissionWaypoints_.isEmpty()) {
    runMapScript(QStringLiteral("window.clearActiveMissionRoute();"));
    return;
  }

  QJsonArray waypointPayload;
  for (const auto& waypoint : activeMissionWaypoints_) {
    waypointPayload.append(
        QJsonObject{{"latitude", waypoint.latitude}, {"longitude", waypoint.longitude}});
  }

  const QString scriptPayload =
      QString::fromUtf8(QJsonDocument(waypointPayload).toJson(QJsonDocument::Compact));
  runMapScript(QStringLiteral("window.setActiveMissionRoute(%1);").arg(scriptPayload));
}

void MapWidget::syncPlotModeEnabled() {
  runMapScript(QStringLiteral("window.setPlotModeEnabled(%1, false);")
                   .arg(plotModeEnabled_ ? "true" : "false"));
}

void MapWidget::syncActiveAsset() {
  if (!hasActiveAsset_) {
    runMapScript(QStringLiteral("window.clearActiveAsset();"));
    return;
  }

  runMapScript(QStringLiteral("window.setActiveAsset(%1);").arg(toJsStringLiteral(activeAssetId_)));
}

void MapWidget::onWaypointPlotted(double latitude, double longitude) {
  // Leaflet reports unwrapped longitudes after the user pans across the antimeridian.
  emit waypointPlotted(latitude, domain::navigation::normalizedLongitudeDegrees(longitude));
}

void MapWidget::onGotoTargetMoved(const QString& assetId, double latitude, double longitude) {
  if (assetId.isEmpty()) {
    return;
  }

  longitude = domain::navigation::normalizedLongitudeDegrees(longitude);

  if (!std::isfinite(latitude) || !std::isfinite(longitude) || latitude < -90.0 ||
      latitude > 90.0 || longitude < -180.0 || longitude > 180.0) {
    return;
  }

  const QString key = QStringLiteral("goto:") + assetId;
  const QString callsign =
      referenceMarkerStates_.contains(key) ? referenceMarkerStates_.value(key).label : assetId;
  referenceMarkerStates_[key] = {"goto", assetId, callsign, latitude, longitude};
  emit gotoTargetMoved(assetId, latitude, longitude);
}

void MapWidget::onGotoTargetCleared(const QString& assetId) {
  if (assetId.isEmpty()) {
    return;
  }

  referenceMarkerStates_.remove(QStringLiteral("goto:") + assetId);
  emit gotoTargetCleared(assetId);
}

void MapWidget::onPlotModeChanged(bool enabled) {
  plotModeEnabled_ = enabled;
  emit plotModeChanged(enabled);
}

void MapWidget::onMapInitialized() {
  mapReady_ = true;
  retryTimer_->stop();
  if (retryPolicy_.attempts() > 0) {
    qInfo() << "MapWidget map page loaded after" << retryPolicy_.attempts() << "retries";
  }
  retryPolicy_.reset();
  syncActiveAsset();
  syncAllAssetLocations();
  syncAllReferenceMarkers();
  syncMissionDraftWaypoints();
  syncActiveMissionWaypoints();
  syncPlotModeEnabled();
}

void MapWidget::scheduleReloadRetry() {
  if (retryTimer_->isActive()) {
    return;
  }
  const int delayMs = retryPolicy_.nextDelayMs();
  qWarning() << "MapWidget map page failed to load or initialise; retrying in" << delayMs
             << "ms (attempt" << retryPolicy_.attempts() << ")";
  retryTimer_->start(delayMs);
}

bool MapWidget::runMapScript(const QString& script) {
  if (!mapReady_) {
    qWarning() << "MapWidget skipped map script because the map is not ready yet";
    return false;
  }

  page()->runJavaScript(script);
  return true;
}

} // namespace e2c::ui::widgets
