#include "ui/widgets/MapWidget.h"

#include <QWebEngineSettings>
#include <QString>

namespace e2c::ui::widgets {

namespace {

constexpr double kDefaultLatitude = 14.7611;
constexpr double kDefaultLongitude = 74.1189;
constexpr int kDefaultZoom = 10;
constexpr auto kMapBaseUrl = "https://cdn.jsdelivr.net/";

QString buildMapHtml(double latitude, double longitude) {
  return QStringLiteral(R"HTML(
<!DOCTYPE html>
<html lang="en">
  <head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <link rel="stylesheet" href="https://unpkg.com/leaflet@1.9.4/dist/leaflet.css">
    <style>
      html, body, #map {
        height: 100%;
        margin: 0;
      }

      body {
        position: relative;
      }

      body {
        background: #0b1720;
      }

      .leaflet-container {
        background: #0b1720;
        font-family: sans-serif;
      }

      .map-controls {
        position: absolute;
        top: 8px;
        left: 8px;
        z-index: 1000;
        display: flex;
        flex-direction: column;
        gap: 10px;
      }

      .map-controls-group {
        display: flex;
        flex-direction: column;
        gap: 5px;
      }

      .map-controls button {
        width: 32px;
        height: 32px;
        padding: 0;
        border-radius: 6px;
        display: flex;
        align-items: center;
        justify-content: center;
        font-family: inherit;
        font-size: 15px;
        font-weight: 600;
        line-height: 1;
      }

      .map-controls button[data-icon="target"],
      .map-controls button[data-icon="focus"],
      .map-controls button[data-icon="home"] {
        font-size: 13px;
      }

      .map-coordinate-display {
        position: absolute;
        left: 8px;
        bottom: 8px;
        z-index: 1000;
        padding: 8px 12px;
        border: 1px solid rgba(15, 23, 42, 0.2);
        border-radius: 8px;
        background: rgba(255, 255, 255, 0.9);
        color: #0f172a;
        font-size: 13px;
        font-weight: 600;
        line-height: 1;
        letter-spacing: 0.02em;
        pointer-events: none;
      }

      .asset-marker {
        width: 56px;
        height: 56px;
        display: flex;
        align-items: center;
        justify-content: center;
      }

      .asset-marker svg {
        width: 56px;
        height: 56px;
        overflow: visible;
        filter: drop-shadow(0 8px 18px rgba(8, 15, 30, 0.45));
      }

      .asset-marker .pulse {
        transform-origin: 32px 32px;
        animation: asset-pulse 1.8s ease-out infinite;
      }

      .asset-marker .aircraft {
        transform-origin: 32px 32px;
        transform: rotate(35deg);
      }

      @keyframes asset-pulse {
        0% {
          opacity: 0.65;
          transform: scale(0.92);
        }

        75% {
          opacity: 0;
          transform: scale(1.35);
        }

        100% {
          opacity: 0;
          transform: scale(1.35);
        }
      }
    </style>
  </head>
  <body>
    <div class="map-controls">
      <div class="map-controls-group">
        <button type="button" id="zoomInButton" title="Zoom in" aria-label="Zoom in">+</button>
        <button type="button" id="zoomOutButton" title="Zoom out" aria-label="Zoom out">−</button>
      </div>
      <div class="map-controls-group">
        <button type="button" id="centerButton" data-icon="target" title="Center asset" aria-label="Center asset">⌖</button>
        <button type="button" id="focusButton" data-icon="focus" title="Focus asset" aria-label="Focus asset">◎</button>
        <button type="button" id="homeButton" data-icon="home" title="Go home" aria-label="Go home">⌂</button>
      </div>
    </div>
    <div class="map-coordinate-display" id="coordinateDisplay"></div>
    <div id="map"></div>

    <script src="https://unpkg.com/leaflet@1.9.4/dist/leaflet.js"></script>
    <script>
      const initialLatitude = %1;
      const initialLongitude = %2;
      const homeLatitude = %4;
      const homeLongitude = %5;
      const focusZoom = 13;
      const map = L.map('map', {
        zoomControl: false,
        attributionControl: true
      }).setView([initialLatitude, initialLongitude], %3);

      L.tileLayer('https://{s}.basemaps.cartocdn.com/light_all/{z}/{x}/{y}{r}.png', {
        subdomains: 'abcd',
        maxZoom: 19,
        attribution: '&copy; OpenStreetMap contributors &copy; CARTO'
      }).addTo(map);

      const assetMarkerIcon = L.divIcon({
        className: '',
        html: `
          <div class="asset-marker" aria-label="Asset position">
            <svg viewBox="0 0 64 64" role="img" focusable="false">
              <circle class="pulse" cx="32" cy="32" r="19" fill="#38bdf8"></circle>
              <circle cx="32" cy="32" r="18" fill="#0f172a" fill-opacity="0.92" stroke="#38bdf8" stroke-width="2"></circle>
              <g class="aircraft">
                <path d="M30 7H34L38 24L52 29V35L38 34L35 57H29L26 34L12 35V29L26 24Z"
                      fill="#f8fafc"
                      stroke="#38bdf8"
                      stroke-width="2"
                      stroke-linejoin="round"></path>
                <circle cx="32" cy="32" r="4.5" fill="#38bdf8"></circle>
              </g>
            </svg>
          </div>`,
        iconSize: [56, 56],
        iconAnchor: [28, 28]
      });

      const assetMarker = L.marker([initialLatitude, initialLongitude], {
        icon: assetMarkerIcon,
        keyboard: false
      }).addTo(map);

      const coordinateDisplay = document.getElementById('coordinateDisplay');
      const formatCoordinate = (value, positiveDirection, negativeDirection) =>
          `${Math.abs(value).toFixed(4)}°${value >= 0 ? positiveDirection : negativeDirection}`;
      let hoveredLatLng = null;
      const updateCoordinateDisplay = (latLng = hoveredLatLng ?? map.getCenter()) => {
        coordinateDisplay.textContent =
            `${formatCoordinate(latLng.lat, 'N', 'S')} ${formatCoordinate(latLng.lng, 'E', 'W')}`;
      };

      window.updateAssetLocation = (latitude, longitude) => {
        assetMarker.setLatLng([latitude, longitude]);
        map.setView([latitude, longitude], map.getZoom(), { animate: true });
      };

      window.zoomMapIn = () => map.zoomIn();
      window.zoomMapOut = () => map.zoomOut();
      window.centerAsset = () => map.panTo(assetMarker.getLatLng(), { animate: true });
      window.focusAsset = () => map.setView(assetMarker.getLatLng(),
                                            Math.max(map.getZoom(), focusZoom),
                                            { animate: true });
      window.goHome = () => map.setView([homeLatitude, homeLongitude], %6,
                                        { animate: true });

      document.getElementById('zoomInButton').addEventListener('click',
                                                               window.zoomMapIn);
      document.getElementById('zoomOutButton').addEventListener('click',
                                                                window.zoomMapOut);
      document.getElementById('centerButton').addEventListener('click',
                                                               window.centerAsset);
      document.getElementById('focusButton').addEventListener('click',
                                                              window.focusAsset);
      document.getElementById('homeButton').addEventListener('click',
                                                             window.goHome);

      map.on('mousemove', (event) => {
        hoveredLatLng = event.latlng;
        updateCoordinateDisplay();
      });
      map.on('mouseout', () => {
        hoveredLatLng = null;
        updateCoordinateDisplay();
      });
      map.on('move zoom', updateCoordinateDisplay);
      updateCoordinateDisplay();
    </script>
  </body>
</html>
)HTML")
      .arg(latitude, 0, 'f', 6)
      .arg(longitude, 0, 'f', 6)
      .arg(kDefaultZoom)
      .arg(kDefaultLatitude, 0, 'f', 6)
      .arg(kDefaultLongitude, 0, 'f', 6)
      .arg(kDefaultZoom);
}

} // namespace

MapWidget::MapWidget(QWidget* parent)
    : QWebEngineView(parent), latitude_(kDefaultLatitude), longitude_(kDefaultLongitude) {
  settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);

  connect(this, &QWebEngineView::loadFinished, this, [this](bool ok) {
    mapReady_ = ok;
    if (ok) {
      syncAssetLocation();
    }
  });

  initializeMap();
}

void MapWidget::centerOn(double latitude, double longitude) {
  latitude_ = latitude;
  longitude_ = longitude;

  if (mapReady_) {
    syncAssetLocation();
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

void MapWidget::syncAssetLocation() {
  runMapScript(QStringLiteral("window.updateAssetLocation(%1, %2);")
                   .arg(latitude_, 0, 'f', 6)
                   .arg(longitude_, 0, 'f', 6));
}

void MapWidget::runMapScript(const QString& script) {
  if (!mapReady_) {
    return;
  }

  page()->runJavaScript(script);
}

} // namespace e2c::ui::widgets
