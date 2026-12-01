#include "ui/widgets/Map3DWidget.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <QUrl>

namespace e2c::ui::widgets {

namespace {

// Telemetry arrives per asset; coalesce bursts into one page update.
constexpr int kPushIntervalMs = 100;
// The page loads MapLibre from this CDN; an https origin lets it start its tile workers.
constexpr auto kPageBaseUrl = "https://cdn.jsdelivr.net/";

QJsonValue optionalNumber(std::optional<double> value) {
  return value.has_value() ? QJsonValue(*value) : QJsonValue();
}

} // namespace

Map3DWidget::Map3DWidget(QWidget* parent) : QWebEngineView(parent) {
  setObjectName("map3DWidget");

  pushTimer_ = new QTimer(this);
  pushTimer_->setSingleShot(true);
  pushTimer_->setInterval(kPushIntervalMs);
  connect(pushTimer_, &QTimer::timeout, this, &Map3DWidget::pushState);
  connect(this, &QWebEngineView::loadFinished, this, [this](bool ok) {
    pageReady_ = ok;
    pushState();
  });
}

void Map3DWidget::showEvent(QShowEvent* event) {
  QWebEngineView::showEvent(event);
  if (pageRequested_) {
    return;
  }
  pageRequested_ = true;

  QFile pageFile(QStringLiteral(":/resources/map/map3d.html"));
  if (!pageFile.open(QIODevice::ReadOnly)) {
    qWarning("Map3DWidget: cannot open %s", qPrintable(pageFile.fileName()));
    return;
  }
  setHtml(QString::fromUtf8(pageFile.readAll()), QUrl(QString::fromLatin1(kPageBaseUrl)));
}

void Map3DWidget::setAssetLocation(const QString& assetId, const QString& callsign, double latitude,
                                   double longitude, std::optional<double> altitudeMeters,
                                   std::optional<double> headingDeg, const QString& assetType) {
  assets_.insert(assetId, QJsonObject{{"id", assetId},
                                      {"callsign", callsign},
                                      {"lat", latitude},
                                      {"lon", longitude},
                                      {"alt", optionalNumber(altitudeMeters)},
                                      {"heading", optionalNumber(headingDeg)},
                                      {"type", assetType}});
  schedulePush();
}

void Map3DWidget::removeAsset(const QString& assetId) {
  assets_.remove(assetId);
  homes_.remove(assetId);
  schedulePush();
}

void Map3DWidget::setAssetHomeLocation(const QString& assetId, const QString& label,
                                       double latitude, double longitude) {
  homes_.insert(
      assetId,
      QJsonObject{{"id", assetId}, {"label", label}, {"lat", latitude}, {"lon", longitude}});
  schedulePush();
}

void Map3DWidget::clearAssetHomeLocation(const QString& assetId) {
  homes_.remove(assetId);
  schedulePush();
}

void Map3DWidget::setActiveMissionWaypoints(
    const QVector<domain::navigation::GeoPoint>& waypoints) {
  mission_ = waypoints;
  schedulePush();
}

void Map3DWidget::setActiveAsset(const QString& assetId) {
  activeAssetId_ = assetId;
  schedulePush();
}

void Map3DWidget::schedulePush() {
  if (pageReady_ && !pushTimer_->isActive()) {
    pushTimer_->start();
  }
}

void Map3DWidget::pushState() {
  if (!pageReady_) {
    return;
  }

  QJsonArray mission;
  for (const auto& waypoint : mission_) {
    mission.append(QJsonObject{
        {"lat", waypoint.latitude}, {"lon", waypoint.longitude}, {"alt", waypoint.altitudeMeters}});
  }
  QJsonArray assets;
  for (const auto& asset : assets_) {
    assets.append(asset);
  }
  QJsonArray homes;
  for (const auto& home : homes_) {
    homes.append(home);
  }
  const QJsonObject state{
      {"assets", assets}, {"homes", homes}, {"mission", mission}, {"activeId", activeAssetId_}};
  page()->runJavaScript(
      QString("window.e2c3d && window.e2c3d.sync(%1);")
          .arg(QString::fromUtf8(QJsonDocument(state).toJson(QJsonDocument::Compact))));
}

} // namespace e2c::ui::widgets
