#include "ui/widgets/MapWidget.h"

#include <QUrl>
#include <QString>

namespace e2c::ui::widgets {

namespace {

constexpr double kDefaultLatitude = 14.7611;
constexpr double kDefaultLongitude = 74.1189;
constexpr double kLatitudeSpan = 0.25;
constexpr double kLongitudeSpan = 0.25;

QUrl buildMapUrl(double latitude, double longitude) {
  const double minLongitude = longitude - kLongitudeSpan;
  const double minLatitude = latitude - kLatitudeSpan;
  const double maxLongitude = longitude + kLongitudeSpan;
  const double maxLatitude = latitude + kLatitudeSpan;

  const QString url = QString("https://www.openstreetmap.org/export/embed.html"
                              "?bbox=%1,%2,%3,%4&layer=mapnik&marker=%5,%6")
                          .arg(minLongitude, 0, 'f', 6)
                          .arg(minLatitude, 0, 'f', 6)
                          .arg(maxLongitude, 0, 'f', 6)
                          .arg(maxLatitude, 0, 'f', 6)
                          .arg(latitude, 0, 'f', 6)
                          .arg(longitude, 0, 'f', 6);

  return QUrl(url);
}

} // namespace

MapWidget::MapWidget(QWidget* parent) : QWebEngineView(parent) {
  centerOn(kDefaultLatitude, kDefaultLongitude);
}

void MapWidget::centerOn(double latitude, double longitude) {
  loadMap(latitude, longitude);
}

void MapWidget::loadMap(double latitude, double longitude) {
  load(buildMapUrl(latitude, longitude));
}

} // namespace e2c::ui::widgets
