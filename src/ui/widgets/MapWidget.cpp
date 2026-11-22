#include "ui/widgets/MapWidget.h"

#include "domain/navigation/GeoMath.h"

#include <cmath>
#include <QDebug>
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

      .leaflet-container.is-plotting {
        cursor: pointer;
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
      .map-controls button[data-icon="plot"],
      .map-controls button[data-icon="home"] {
        font-size: 13px;
      }

      .map-controls button.is-active {
        outline: 2px solid rgba(14, 165, 233, 0.8);
        outline-offset: 1px;
      }

      .map-controls button:disabled {
        cursor: not-allowed;
        opacity: 0.45;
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
        width: 34px;
        height: 34px;
        display: flex;
        align-items: center;
        justify-content: center;
      }

      .asset-marker svg {
        width: 34px;
        height: 34px;
        overflow: visible;
        filter: drop-shadow(0 8px 18px rgba(8, 15, 30, 0.45));
      }

      .asset-marker .pulse {
        transform-origin: 32px 32px;
        animation: asset-pulse 1.8s ease-out infinite;
      }

      .asset-marker .aircraft {
        transform-origin: 32px 32px;
        transition: transform 0.3s ease-out;
      }

      .route-point-marker {
        width: 24px;
        height: 24px;
        display: flex;
        align-items: center;
        justify-content: center;
      }

      .route-point-marker svg {
        width: 24px;
        height: 24px;
        overflow: visible;
        filter: drop-shadow(0 6px 12px rgba(8, 15, 30, 0.32));
      }

      .route-point-marker text {
        font-family: sans-serif;
        font-size: 16px;
        font-weight: 700;
      }

      .home-marker {
        width: 32px;
        height: 32px;
        display: flex;
        align-items: center;
        justify-content: center;
      }

      .home-marker svg {
        width: 32px;
        height: 32px;
        overflow: visible;
        filter: drop-shadow(0 8px 18px rgba(8, 15, 30, 0.38));
      }

      .mission-draft-point-marker {
        width: 26px;
        height: 26px;
        display: flex;
        align-items: center;
        justify-content: center;
      }

      .mission-draft-point-marker svg {
        width: 26px;
        height: 26px;
        overflow: visible;
        filter: drop-shadow(0 6px 12px rgba(8, 15, 30, 0.32));
      }

      .mission-draft-point-marker text {
        font-family: sans-serif;
        font-size: 16px;
        font-weight: 700;
        dominant-baseline: middle;
        text-anchor: middle;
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
        <button type="button" id="centerButton" data-icon="target" title="Fit all assets" aria-label="Fit all assets" disabled>⌖</button>
        <button type="button" id="plotPointButton" data-icon="plot" title="Plot route point" aria-label="Plot route point" aria-pressed="false">◎</button>
        <button type="button" id="homeButton" data-icon="home" title="Go home" aria-label="Go home">⌂</button>
      </div>
    </div>
    <div class="map-coordinate-display" id="coordinateDisplay"></div>
    <div id="map"></div>

    <script src="https://unpkg.com/leaflet@1.9.4/dist/leaflet.js"></script>
    <script src="qrc:///qtwebchannel/qwebchannel.js"></script>
    <script>
      const initialLatitude = %1;
      const initialLongitude = %2;
      const map = L.map('map', {
        zoomControl: false,
        attributionControl: false
      }).setView([initialLatitude, initialLongitude], %3);

      // Esri World Imagery satellite basemap. ArcGIS tiles use {z}/{y}/{x}
      // ordering; Leaflet substitutes each placeholder wherever it appears.
      L.tileLayer('https://services.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}', {
        maxZoom: 19
      }).addTo(map);

      // Transparent reference overlays add labels (place names, boundaries,
      // roads) on top of the imagery for the "imagery hybrid" look. These stay
      // in Leaflet's tile pane, so they render above the imagery but below the
      // asset, route, and mission markers.
      L.tileLayer('https://services.arcgisonline.com/ArcGIS/rest/services/Reference/World_Boundaries_and_Places/MapServer/tile/{z}/{y}/{x}', {
        maxZoom: 19
      }).addTo(map);
      L.tileLayer('https://services.arcgisonline.com/ArcGIS/rest/services/Reference/World_Transportation/MapServer/tile/{z}/{y}/{x}', {
        maxZoom: 19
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
        iconSize: [34, 34],
        iconAnchor: [17, 17]
      });
      const homeMarkerIcon = L.divIcon({
        className: '',
        html: `
          <div class="home-marker" aria-label="Home position">
            <svg viewBox="0 0 64 64" role="img" focusable="false">
              <path d="M12 31L32 14L52 31V53H38V41H26V53H12Z"
                    fill="#f8fafc"
                    stroke="#f97316"
                    stroke-width="3"
                    stroke-linejoin="round"></path>
              <circle cx="32" cy="32" r="25" fill="none" stroke="#f97316" stroke-width="2"
                      stroke-dasharray="4 5" opacity="0.65"></circle>
            </svg>
          </div>`,
        iconSize: [32, 32],
        iconAnchor: [16, 0]
      });

      const routeLayer = L.layerGroup().addTo(map);
      const homeLayer = L.layerGroup().addTo(map);
      const missionDraftLayer = L.layerGroup().addTo(map);
      const activeMissionLayer = L.layerGroup().addTo(map);
      const routePolyline = L.polyline([], {
        color: '#0ea5e9',
        weight: 3,
        opacity: 0.85,
        dashArray: '8 8'
      }).addTo(map);
      const missionDraftPolyline = L.polyline([], {
        color: '#f59e0b',
        weight: 2,
        opacity: 0.95
      }).addTo(map);
      const activeMissionPolyline = L.polyline([], {
        color: '#22c55e',
        weight: 3,
        opacity: 0.9,
        dashArray: '10 6'
      }).addTo(map);
      const assetMarkers = new Map();
      const homeMarkers = new Map();
      const gotoTargets = new Map();
      const swarmDestinations = new Map();
      const missionDraftMarkers = [];
      const activeMissionMarkers = [];
      const plotPointButton = document.getElementById('plotPointButton');
      const centerButton = document.getElementById('centerButton');
      const assetTransitionDurationMs = 650;
      let activeAssetId = null;
      let hasActiveAsset = false;
      let hasCenteredInitialAsset = false;
      let plotModeEnabled = false;
      let mapWidgetBridge = null;
      const assetAnimationFrameIds = new Map();

      const coordinateDisplay = document.getElementById('coordinateDisplay');
      const formatCoordinate = (value, positiveDirection, negativeDirection) =>
          `${Math.abs(value).toFixed(4)}°${value >= 0 ? positiveDirection : negativeDirection}`;
      let hoveredLatLng = null;
      const isFiniteLatLng = (latLng) =>
          !!latLng && Number.isFinite(latLng.lat) && Number.isFinite(latLng.lng);
      const updateCoordinateDisplay = (latLng = hoveredLatLng ?? map.getCenter()) => {
        if (!isFiniteLatLng(latLng)) {
          return;
        }
        coordinateDisplay.textContent =
            `${formatCoordinate(latLng.lat, 'N', 'S')} ${formatCoordinate(latLng.lng, 'E', 'W')}`;
      };
      const getActiveMarkerEntry = () => {
        if (hasActiveAsset) {
          if (assetMarkers.has(activeAssetId)) {
            return assetMarkers.get(activeAssetId);
          }

          return null;
        }
        return null;
      };
      const formatDistance = (distanceMeters) => {
        if (!Number.isFinite(distanceMeters)) {
          return 'distance unavailable';
        }
        if (distanceMeters < 1000) {
          return `${Math.round(distanceMeters)} m`;
        }
        const decimalPlaces = distanceMeters < 10000 ? 2 : 1;
        return `${(distanceMeters / 1000).toFixed(decimalPlaces)} km`;
      };
      const earthRadiusMeters = %4;
      const geographicDistanceMeters = (origin, destination) => {
        if (!origin || !destination) {
          return Number.NaN;
        }
        const latitude1 = origin.lat * Math.PI / 180;
        const latitude2 = destination.lat * Math.PI / 180;
        const latitudeDelta = latitude2 - latitude1;
        const rawLongitudeDelta = (destination.lng - origin.lng) * Math.PI / 180;
        const longitudeDelta =
            Math.atan2(Math.sin(rawLongitudeDelta), Math.cos(rawLongitudeDelta));
        const haversine =
            Math.sin(latitudeDelta / 2) ** 2 +
            Math.cos(latitude1) * Math.cos(latitude2) * Math.sin(longitudeDelta / 2) ** 2;
        return 2 * earthRadiusMeters *
            Math.atan2(Math.sqrt(haversine), Math.sqrt(Math.max(0, 1 - haversine)));
      };
      const buildDistanceTooltipContent = (label, distanceText) => {
        const tooltipContent = document.createElement('span');
        tooltipContent.textContent = `${label} • ${distanceText}`;
        return tooltipContent;
      };
      const updateGotoTargetTooltip = (assetId) => {
        if (!assetId || !gotoTargets.has(assetId)) {
          return;
        }
        const targetEntry = gotoTargets.get(assetId);
        const assetEntry = assetMarkers.get(assetId);
        const distance =
            geographicDistanceMeters(
                assetEntry ? assetEntry.marker.getLatLng() : null,
                targetEntry.marker.getLatLng());
        targetEntry.marker.setTooltipContent(
            buildDistanceTooltipContent(
                `Goto: ${targetEntry.callsign || assetId}`,
                `${formatDistance(distance)} from vehicle`));
      };
      const swarmCentroid = (memberAssetIds) => {
        if (!Array.isArray(memberAssetIds)) {
          return null;
        }
        const positions = memberAssetIds
            .filter((assetId) => assetMarkers.has(assetId))
            .map((assetId) => assetMarkers.get(assetId).marker.getLatLng());
        if (positions.length === 0) {
          return null;
        }
        const latitude =
            positions.reduce((sum, position) => sum + position.lat, 0) / positions.length;
        const longitudeSin = positions.reduce(
            (sum, position) => sum + Math.sin(position.lng * Math.PI / 180), 0);
        const longitudeCos = positions.reduce(
            (sum, position) => sum + Math.cos(position.lng * Math.PI / 180), 0);
        const longitude = Math.atan2(longitudeSin, longitudeCos) * 180 / Math.PI;
        return L.latLng(latitude, longitude);
      };
      const updateSwarmDestinationTooltip = (groupId) => {
        if (!groupId || !swarmDestinations.has(groupId)) {
          return;
        }
        const destinationEntry = swarmDestinations.get(groupId);
        const centroid = swarmCentroid(destinationEntry.memberAssetIds);
        const distance =
            geographicDistanceMeters(centroid, destinationEntry.marker.getLatLng());
        destinationEntry.marker.setTooltipContent(
            buildDistanceTooltipContent(
                `Swarm: ${destinationEntry.label || groupId}`,
                `${formatDistance(distance)} from swarm center`));
      };
      const updateSwarmDistancesForAsset = (assetId) => {
        swarmDestinations.forEach((entry, groupId) => {
          if (entry.memberAssetIds.includes(assetId)) {
            updateSwarmDestinationTooltip(groupId);
          }
        });
      };
      const updateGotoPath = (assetId) => {
        updateGotoTargetTooltip(assetId);
        if (assetId === activeAssetId) {
          updateRoutePath();
        }
      };
      const updateRoutePath = () => {
        const activeMarkerEntry = getActiveMarkerEntry();
        if (!activeMarkerEntry || !activeAssetId || !gotoTargets.has(activeAssetId)) {
          routePolyline.setLatLngs([]);
          return;
        }

        const gotoTargetEntry = gotoTargets.get(activeAssetId);
        routePolyline.setLatLngs([
          activeMarkerEntry.marker.getLatLng(),
          gotoTargetEntry.marker.getLatLng()
        ]);
      };
      const interpolate = (start, end, progress) => start + ((end - start) * progress);
      const easeOutCubic = (progress) => 1 - Math.pow(1 - progress, 3);
      const animateAssetMarkerTo = (assetId, markerEntry, targetLatLng) => {
        const startLatLng = markerEntry.marker.getLatLng();
        if (assetAnimationFrameIds.has(assetId)) {
          cancelAnimationFrame(assetAnimationFrameIds.get(assetId));
          assetAnimationFrameIds.delete(assetId);
        }

        const distance = startLatLng.distanceTo(targetLatLng);
        if (distance < 0.5) {
          markerEntry.marker.setLatLng(targetLatLng);
          updateGotoPath(assetId);
          updateSwarmDistancesForAsset(assetId);
          return;
        }

        const animationStartTime = performance.now();
        const step = (now) => {
          const linearProgress =
              Math.min(1, (now - animationStartTime) / assetTransitionDurationMs);
          const easedProgress = easeOutCubic(linearProgress);
          const nextLatLng = L.latLng(
              interpolate(startLatLng.lat, targetLatLng.lat, easedProgress),
              interpolate(startLatLng.lng, targetLatLng.lng, easedProgress));

          markerEntry.marker.setLatLng(nextLatLng);
          updateGotoPath(assetId);
          updateSwarmDistancesForAsset(assetId);

          if (linearProgress < 1) {
            assetAnimationFrameIds.set(assetId, requestAnimationFrame(step));
            return;
          }

          assetAnimationFrameIds.delete(assetId);
        };

        assetAnimationFrameIds.set(assetId, requestAnimationFrame(step));
      };
      const buildTooltipContent = (callsign) => {
        const tooltipContent = document.createElement('span');
        tooltipContent.textContent = callsign;
        return tooltipContent;
      };
      const normalizeHeadingDeg = (headingDeg) => {
        if (!Number.isFinite(headingDeg)) {
          return null;
        }

        return ((headingDeg % 360) + 360) % 360;
      };
      const applyAssetMarkerHeading = (markerEntry, headingDeg) => {
        markerEntry.headingDeg = normalizeHeadingDeg(headingDeg);
        const markerElement = markerEntry.marker.getElement();
        if (!markerElement) {
          return;
        }

        const aircraftElement = markerElement.querySelector('.aircraft');
        if (!aircraftElement) {
          return;
        }

        if (markerEntry.headingDeg === null) {
          aircraftElement.style.removeProperty('transform');
          return;
        }

        aircraftElement.style.transform = `rotate(${markerEntry.headingDeg}deg)`;
      };
      const buildHomeTooltipContent = (callsign) => {
        const tooltipContent = document.createElement('span');
        tooltipContent.textContent = callsign ? `${callsign} home` : 'Home';
        return tooltipContent;
      };
      const ensureAssetMarker = (assetId, callsign, latitude, longitude, headingDeg) => {
        if (assetMarkers.has(assetId)) {
          const markerEntry = assetMarkers.get(assetId);
          if (markerEntry.callsign !== callsign) {
            markerEntry.callsign = callsign;
            markerEntry.marker.unbindTooltip();
            markerEntry.marker.bindTooltip(buildTooltipContent(callsign), { direction: 'top' });
          }
          applyAssetMarkerHeading(markerEntry, headingDeg);
          return markerEntry;
        }

        const marker = L.marker([latitude, longitude], {
          icon: assetMarkerIcon,
          keyboard: false,
          zIndexOffset: 1000
        }).addTo(map);
        marker.bindTooltip(buildTooltipContent(callsign), { direction: 'top' });

        const markerEntry = { marker, callsign, headingDeg: null };
        applyAssetMarkerHeading(markerEntry, headingDeg);
        assetMarkers.set(assetId, markerEntry);
        return markerEntry;
      };
      const ensureHomeMarker = (assetId, callsign, latitude, longitude) => {
        if (homeMarkers.has(assetId)) {
          const markerEntry = homeMarkers.get(assetId);
          if (markerEntry.callsign !== callsign) {
            markerEntry.callsign = callsign;
            markerEntry.marker.unbindTooltip();
            markerEntry.marker.bindTooltip(buildHomeTooltipContent(callsign), {
              direction: 'top'
            });
          }
          return markerEntry;
        }

        const marker = L.marker([latitude, longitude], {
          icon: homeMarkerIcon,
          keyboard: false,
          zIndexOffset: -1000
        }).addTo(homeLayer);
        marker.bindTooltip(buildHomeTooltipContent(callsign), { direction: 'top' });

        const markerEntry = { marker, callsign };
        homeMarkers.set(assetId, markerEntry);
        return markerEntry;
      };
      const getActiveHomeMarkerEntry = () => {
        if (activeAssetId && homeMarkers.has(activeAssetId)) {
          return homeMarkers.get(activeAssetId);
        }

        return null;
      };
      const buildGotoTargetIcon = () => L.divIcon({
        className: '',
        html: `
          <div class="route-point-marker" aria-label="Goto target">
            <svg viewBox="0 0 48 48" role="img" focusable="false">
              <circle cx="24" cy="24" r="15" fill="#0f172a" fill-opacity="0.92" stroke="#0ea5e9" stroke-width="3"></circle>
              <circle cx="24" cy="24" r="5" fill="#f8fafc"></circle>
            </svg>
          </div>`,
        iconSize: [24, 24],
        iconAnchor: [12, 12]
      });
      const buildMissionDraftPointIcon = (index) => L.divIcon({
        className: '',
        html: `
          <div class="mission-draft-point-marker" aria-label="Mission waypoint">
            <svg viewBox="0 0 48 48" role="img" focusable="false">
              <circle cx="24" cy="24" r="16" fill="#111827" stroke="#f59e0b" stroke-width="3"></circle>
              <text x="24" y="24" fill="#f8fafc">${index}</text>
            </svg>
          </div>`,
        iconSize: [26, 26],
        iconAnchor: [13, 13]
      });
      const buildActiveMissionPointIcon = (index) => L.divIcon({
        className: '',
        html: `
          <div class="mission-draft-point-marker" aria-label="Active mission waypoint">
            <svg viewBox="0 0 48 48" role="img" focusable="false">
              <circle cx="24" cy="24" r="16" fill="#111827" stroke="#22c55e" stroke-width="3"></circle>
              <text x="24" y="24" fill="#f8fafc">${index}</text>
            </svg>
          </div>`,
        iconSize: [26, 26],
        iconAnchor: [13, 13]
      });
      const clearMissionDraftRoute = () => {
        missionDraftMarkers.forEach((marker) => missionDraftLayer.removeLayer(marker));
        missionDraftMarkers.length = 0;
        missionDraftPolyline.setLatLngs([]);
      };
      const setMissionDraftRoute = (points) => {
        clearMissionDraftRoute();
        if (!Array.isArray(points)) {
          return;
        }

        const latLngs = [];
        points.forEach((point, index) => {
          if (!point || !Number.isFinite(point.latitude) || !Number.isFinite(point.longitude)) {
            return;
          }

          const latLng = L.latLng(point.latitude, point.longitude);
          latLngs.push(latLng);
          const marker = L.marker(latLng, {
            icon: buildMissionDraftPointIcon(index + 1),
            keyboard: false,
            zIndexOffset: 500
          }).addTo(missionDraftLayer);
          marker.bindTooltip(`WP ${index + 1}`, { direction: 'top' });
          missionDraftMarkers.push(marker);
        });

        missionDraftPolyline.setLatLngs(latLngs);
      };
      const clearActiveMissionRoute = () => {
        activeMissionMarkers.forEach((marker) => activeMissionLayer.removeLayer(marker));
        activeMissionMarkers.length = 0;
        activeMissionPolyline.setLatLngs([]);
      };
      const setActiveMissionRoute = (points) => {
        clearActiveMissionRoute();
        if (!Array.isArray(points)) {
          return;
        }

        const latLngs = [];
        points.forEach((point, index) => {
          if (!point || !Number.isFinite(point.latitude) || !Number.isFinite(point.longitude)) {
            return;
          }

          const latLng = L.latLng(point.latitude, point.longitude);
          latLngs.push(latLng);
          const marker = L.marker(latLng, {
            icon: buildActiveMissionPointIcon(index + 1),
            keyboard: false,
            zIndexOffset: 450
          }).addTo(activeMissionLayer);
          marker.bindTooltip(`Mission WP ${index + 1}`, { direction: 'top' });
          activeMissionMarkers.push(marker);
        });

        activeMissionPolyline.setLatLngs(latLngs);
      };
      const isGotoTargetEditable = (assetId) => hasActiveAsset && activeAssetId === assetId;
      const updateGotoTargetInteractivity = (assetId) => {
        if (!assetId || !gotoTargets.has(assetId)) {
          return;
        }

        const gotoTargetEntry = gotoTargets.get(assetId);
        if (isGotoTargetEditable(assetId)) {
          if (gotoTargetEntry.marker.dragging) {
            gotoTargetEntry.marker.dragging.enable();
          }
          return;
        }

        if (gotoTargetEntry.marker.dragging) {
          gotoTargetEntry.marker.dragging.disable();
        }
      };
      const refreshGotoTargetInteractivity = () => {
        gotoTargets.forEach((_entry, assetId) => updateGotoTargetInteractivity(assetId));
      };
      const clearGotoTarget = (assetId, shouldNotifyBridge = true) => {
        if (!assetId || !gotoTargets.has(assetId)) {
          return;
        }

        const gotoTargetEntry = gotoTargets.get(assetId);
        routeLayer.removeLayer(gotoTargetEntry.marker);
        gotoTargets.delete(assetId);
        if (shouldNotifyBridge && mapWidgetBridge &&
            typeof mapWidgetBridge.onGotoTargetCleared === 'function') {
          mapWidgetBridge.onGotoTargetCleared(assetId);
        }
        updateRoutePath();
      };
      const upsertGotoTarget = (assetId, latitude, longitude, callsign) => {
        if (!assetId) {
          return;
        }

        if (gotoTargets.has(assetId)) {
          const gotoTargetEntry = gotoTargets.get(assetId);
          gotoTargetEntry.callsign = callsign;
          gotoTargetEntry.marker.setLatLng([latitude, longitude]);
          updateGotoTargetInteractivity(assetId);
          updateGotoPath(assetId);
          return;
        }

        const marker = L.marker([latitude, longitude], {
          icon: buildGotoTargetIcon(),
          draggable: false,
          keyboard: false
        });
        marker.bindTooltip(buildDistanceTooltipContent(
            `Goto: ${callsign || assetId}`, 'distance unavailable'), {
          permanent: true,
          direction: 'top',
          offset: [0, -10]
        });

        marker.on('drag', () => {
          if (!isGotoTargetEditable(assetId)) {
            return;
          }

          updateGotoPath(assetId);
        });
        marker.on('dragend', () => {
          if (!isGotoTargetEditable(assetId)) {
            return;
          }

          if (mapWidgetBridge && typeof mapWidgetBridge.onGotoTargetMoved === 'function') {
            const latLng = marker.getLatLng();
            mapWidgetBridge.onGotoTargetMoved(assetId, latLng.lat, latLng.lng);
          }
        });
        marker.on('click', (event) => {
          if (!isGotoTargetEditable(assetId)) {
            return;
          }

          L.DomEvent.stopPropagation(event);
          clearGotoTarget(assetId);
        });
        marker.on('contextmenu', (event) => {
          if (!isGotoTargetEditable(assetId)) {
            return;
          }

          L.DomEvent.stopPropagation(event);
          clearGotoTarget(assetId);
        });
        marker.addTo(routeLayer);

        gotoTargets.set(assetId, { marker, callsign });
        updateGotoTargetInteractivity(assetId);
        updateGotoPath(assetId);
        updateRoutePath();
      };
      const updatePlotButtonState = () => {
        plotPointButton.classList.toggle('is-active', plotModeEnabled);
        plotPointButton.setAttribute('aria-pressed', plotModeEnabled ? 'true' : 'false');
        map.getContainer().classList.toggle('is-plotting', plotModeEnabled);
      };

      window.upsertAssetLocation = ({ id, callsign, latitude, longitude, heading }) => {
        if (!id) {
          return;
        }

        if (!Number.isFinite(latitude) || !Number.isFinite(longitude) || latitude < -90 ||
            latitude > 90 || longitude < -180 || longitude > 180) {
          return;
        }

        const targetLatLng = L.latLng(latitude, longitude);
        const markerEntry =
            ensureAssetMarker(id, callsign || id, latitude, longitude, heading);
        animateAssetMarkerTo(id, markerEntry, targetLatLng);
        centerButton.disabled = false;

        // Establish a useful initial view, then leave the camera entirely under
        // operator control. Telemetry updates must never undo a manual pan or zoom.
        if (!hasCenteredInitialAsset) {
          hasCenteredInitialAsset = true;
          map.panTo(targetLatLng, { animate: false });
        }
      };
      window.upsertHomeLocation = ({ id, callsign, latitude, longitude }) => {
        if (!id) {
          return;
        }

        if (!Number.isFinite(latitude) || !Number.isFinite(longitude) || latitude < -90 ||
            latitude > 90 || longitude < -180 || longitude > 180) {
          return;
        }

        const markerEntry = ensureHomeMarker(id, callsign || id, latitude, longitude);
        markerEntry.marker.setLatLng(L.latLng(latitude, longitude));
      };
      window.clearHomeLocation = (assetId) => {
        if (!assetId || !homeMarkers.has(assetId)) {
          return;
        }

        const markerEntry = homeMarkers.get(assetId);
        homeLayer.removeLayer(markerEntry.marker);
        homeMarkers.delete(assetId);
      };
      window.upsertSwarmDestination = ({
        id,
        label,
        latitude,
        longitude,
        memberAssetIds = []
      }) => {
        if (!id || !Number.isFinite(latitude) || !Number.isFinite(longitude)) {
          return;
        }
        const latLng = L.latLng(latitude, longitude);
        if (swarmDestinations.has(id)) {
          const destinationEntry = swarmDestinations.get(id);
          destinationEntry.label = label || id;
          destinationEntry.memberAssetIds =
              Array.isArray(memberAssetIds) ? memberAssetIds : [];
          destinationEntry.marker.setLatLng(latLng);
          updateSwarmDestinationTooltip(id);
          return;
        }
        const marker = L.circleMarker(latLng, {
          radius: 10,
          color: '#f59e0b',
          fillColor: '#fbbf24',
          fillOpacity: 0.35,
          weight: 3
        }).addTo(map);
        marker.bindTooltip(buildDistanceTooltipContent(
            `Swarm: ${label || id}`, 'distance unavailable'), {
          permanent: true,
          direction: 'top',
          offset: [0, -10]
        });
        swarmDestinations.set(id, {
          marker,
          label: label || id,
          memberAssetIds: Array.isArray(memberAssetIds) ? memberAssetIds : []
        });
        updateSwarmDestinationTooltip(id);
      };
      window.clearSwarmDestination = (groupId) => {
        if (!groupId || !swarmDestinations.has(groupId)) {
          return;
        }
        map.removeLayer(swarmDestinations.get(groupId).marker);
        swarmDestinations.delete(groupId);
      };
      window.upsertReferenceMarker = ({
        kind,
        id,
        label,
        latitude,
        longitude,
        memberAssetIds = []
      }) => {
        if (kind === 'home') {
          window.upsertHomeLocation({ id, callsign: label, latitude, longitude });
        } else if (kind === 'goto') {
          window.upsertGotoTarget({ id, callsign: label, latitude, longitude });
        } else if (kind === 'swarm') {
          window.upsertSwarmDestination({
            id,
            label,
            latitude,
            longitude,
            memberAssetIds
          });
        }
      };
      window.clearReferenceMarker = ({ kind, id }) => {
        if (kind === 'home') {
          window.clearHomeLocation(id);
        } else if (kind === 'goto') {
          window.clearGotoTarget(id, false);
        } else if (kind === 'swarm') {
          window.clearSwarmDestination(id);
        }
      };
      window.removeAsset = (assetId) => {
        if (!assetId) {
          return;
        }

        if (assetAnimationFrameIds.has(assetId)) {
          cancelAnimationFrame(assetAnimationFrameIds.get(assetId));
          assetAnimationFrameIds.delete(assetId);
        }

        if (assetMarkers.has(assetId)) {
          const markerEntry = assetMarkers.get(assetId);
          map.removeLayer(markerEntry.marker);
          assetMarkers.delete(assetId);
        }

        if (homeMarkers.has(assetId)) {
          const markerEntry = homeMarkers.get(assetId);
          homeLayer.removeLayer(markerEntry.marker);
          homeMarkers.delete(assetId);
        }

        clearGotoTarget(assetId, false);

        if (activeAssetId === assetId) {
          activeAssetId = null;
          hasActiveAsset = false;
          refreshGotoTargetInteractivity();
          updateRoutePath();
        }

        centerButton.disabled = assetMarkers.size === 0;
      };

      window.zoomMapIn = () => map.zoomIn();
      window.zoomMapOut = () => map.zoomOut();
      window.centerAssets = () => {
        const assetPositions =
            Array.from(assetMarkers.values(), (entry) => entry.marker.getLatLng());
        if (assetPositions.length === 0) {
          return;
        }

        if (assetPositions.length === 1) {
          map.panTo(assetPositions[0], { animate: true });
          return;
        }

        map.fitBounds(L.latLngBounds(assetPositions), {
          animate: true,
          padding: [48, 48],
          maxZoom: 16
        });
      };
      window.setActiveAsset = (assetId) => {
        activeAssetId = assetId || null;
        hasActiveAsset = Boolean(assetId);
        refreshGotoTargetInteractivity();
        updateRoutePath();

        const activeMarkerEntry = getActiveMarkerEntry();
        if (!activeMarkerEntry) {
          return;
        }

        map.panTo(activeMarkerEntry.marker.getLatLng(), {
          animate: true,
          duration: 0.6,
          easeLinearity: 0.2,
          noMoveStart: true
        });
      };
      window.clearActiveAsset = () => {
        activeAssetId = null;
        hasActiveAsset = false;
        refreshGotoTargetInteractivity();
        updateRoutePath();
      };
      window.setPlotModeEnabled = (enabled, shouldNotifyBridge = true) => {
        plotModeEnabled = Boolean(enabled);
        updatePlotButtonState();
        if (shouldNotifyBridge && mapWidgetBridge &&
            typeof mapWidgetBridge.onPlotModeChanged === 'function') {
          mapWidgetBridge.onPlotModeChanged(plotModeEnabled);
        }
      };
      window.togglePlotMode = () => window.setPlotModeEnabled(!plotModeEnabled);
      window.setMissionDraftRoute = (points) => setMissionDraftRoute(points);
      window.clearMissionDraftRoute = () => clearMissionDraftRoute();
      window.setActiveMissionRoute = (points) => setActiveMissionRoute(points);
      window.clearActiveMissionRoute = () => clearActiveMissionRoute();
      window.upsertGotoTarget = ({ id, callsign, latitude, longitude }) => {
        if (!id) {
          return;
        }

        if (!Number.isFinite(latitude) || !Number.isFinite(longitude) || latitude < -90 ||
            latitude > 90 || longitude < -180 || longitude > 180) {
          return;
        }

        upsertGotoTarget(id, latitude, longitude, callsign || id);
      };
      window.clearGotoTarget = (assetId, shouldNotifyBridge = true) =>
          clearGotoTarget(assetId, shouldNotifyBridge);
      window.goHome = () => {
        const activeHomeMarkerEntry = getActiveHomeMarkerEntry();
        if (!activeHomeMarkerEntry) {
          return;
        }

        map.panTo(activeHomeMarkerEntry.marker.getLatLng(), { animate: true });
      };

      document.getElementById('zoomInButton').addEventListener('click',
                                                               window.zoomMapIn);
      document.getElementById('zoomOutButton').addEventListener('click',
                                                                window.zoomMapOut);
      centerButton.addEventListener('click', window.centerAssets);
      document.getElementById('plotPointButton').addEventListener('click',
                                                                  window.togglePlotMode);
      document.getElementById('homeButton').addEventListener('click',
                                                             window.goHome);
      map.on('click', (event) => {
        if (!plotModeEnabled) {
          return;
        }

        if (mapWidgetBridge && typeof mapWidgetBridge.onWaypointPlotted === 'function') {
          mapWidgetBridge.onWaypointPlotted(event.latlng.lat, event.latlng.lng);
        }
      });

      map.on('mousemove', (event) => {
        // A restyle (theme switch) can deliver a mouse move before the view has a size, which
        // Leaflet reports as a NaN position; keep the last good readout instead.
        if (!isFiniteLatLng(event.latlng)) {
          return;
        }
        hoveredLatLng = event.latlng;
        updateCoordinateDisplay();
      });
      map.on('mouseout', () => {
        hoveredLatLng = null;
        updateCoordinateDisplay();
      });
      map.on('move zoom', updateCoordinateDisplay);
      updateCoordinateDisplay();
      updatePlotButtonState();

      if (window.qt && typeof QWebChannel !== 'undefined') {
        new QWebChannel(qt.webChannelTransport, (channel) => {
          mapWidgetBridge = channel.objects.mapWidgetBridge ?? null;
        });
      }

      // Set only if every statement above ran, so a failed Leaflet fetch is detectable.
      window.e2cMapReady = true;
    </script>
  </body>
</html>
)HTML")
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
                                 double longitude, std::optional<double> headingDeg) {
  if (assetId.isEmpty()) {
    return;
  }

  assetMarkerStates_[assetId] = AssetMarkerState{callsign, latitude, longitude, headingDeg};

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
                           {"longitude", markerState.longitude}};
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
