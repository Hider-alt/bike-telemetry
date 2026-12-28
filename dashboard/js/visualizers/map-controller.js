import {
  BASEMAPS,
  ROUTE_COLOR_OPTIONS,
  COLOR_GRADIENT_CSS,
  IMU_MAPPING,
  interpolateColor
} from '../core/config.js';
import { hasValidGpsFix } from '../core/parser.js';

  const SOURCE_ID = 'telemetry-route-src';
  const LAYER_CASING_ID = 'telemetry-route-casing';
  const LAYER_LINE_ID = 'telemetry-route-line';
  const CLICK_SNAP_RADIUS_PX = 44;

  function createEl(className) {
    const el = document.createElement('div');
    el.className = className;
    return el;
  }

  export class TelemetryMap {
    constructor(options) {
      this.onSelectIndex = (options && options.onSelectIndex) || function () {};
      this.map = null;
      this.container = null;
      this.resizeObserver = null;
      this.currentBasemapId = (options && options.basemapId) || BASEMAPS[0].id;
      this.session = null;
      this.colorMetric = 'can_speed_kmh';
      this.activeIndex = 0;

      this.validPoints = []; // [{ idx, lat, lon }]
      this.bounds = null;
      this.routeGeoJson = { type: 'FeatureCollection', features: [] };

      this.startMarker = null;
      this.endMarker = null;
      this.activeMarker = null;
      this.styleLoaded = false;
    }

    init(container, basemapId) {
      if (!container) return null;
      if (this.map && this.container === container) {
        this.map.resize();
        return null;
      }

      if (this.map) {
        this.destroy();
      }

      this.container = container;
      if (basemapId) {
        this.currentBasemapId = basemapId;
      }

      const bm = BASEMAPS.find((b) => b.id === this.currentBasemapId) || BASEMAPS[0];
      this.styleLoaded = false;

      this.map = new window.maplibregl.Map({
        container,
        style: bm.style,
        center: [12.4, 44.2],
        zoom: 16,
        maxZoom: 21,
        attributionControl: { compact: true }
      });

      this.map.addControl(new window.maplibregl.NavigationControl({ showCompass: true }), 'top-right');
      this.map.addControl(new window.maplibregl.ScaleControl({ maxWidth: 100, unit: 'metric' }), 'bottom-right');

      this.map.on('style.load', () => {
        this.styleLoaded = true;
        this.ensureRouteLayers();
      });

      this.map.on('styledata', () => {
        if (!this.map || this.map.getSource(SOURCE_ID)) return;
        if (this.map.isStyleLoaded()) {
          this.styleLoaded = true;
          this.ensureRouteLayers();
        }
      });

      this.map.on('idle', () => {
        if (this.map && !this.map.getSource(SOURCE_ID) && this.routeGeoJson.features.length > 0) {
          this.styleLoaded = true;
          this.ensureRouteLayers();
        }
      });

      this.map.on('click', (evt) => {
        this.handleMapClick(evt);
      });

      if (typeof window.ResizeObserver !== 'undefined') {
        this.resizeObserver = new window.ResizeObserver(() => {
          this.resize();
        });
        this.resizeObserver.observe(container);
      }

      // Re-apply session data if it arrived before the container mounted
      if (this.session) {
        const legend = this.rebuildRoute(this.colorMetric);
        this.updateMarkers();
        this.fitToRoute(true);
        return legend;
      }
      return null;
    }

    destroy() {
      if (this.resizeObserver) {
        this.resizeObserver.disconnect();
        this.resizeObserver = null;
      }
      this.clearMarkers();
      if (this.map) {
        this.map.remove();
        this.map = null;
      }
      this.container = null;
      this.styleLoaded = false;
    }

    resize() {
      if (this.map) {
        this.map.resize();
      }
    }

    setBasemap(basemapId) {
      if (!this.map || basemapId === this.currentBasemapId) return;
      const bm = BASEMAPS.find((b) => b.id === basemapId);
      if (!bm) return;
      this.currentBasemapId = bm.id;
      this.styleLoaded = false;
      this.map.setStyle(bm.style, { diff: false });
    }

    setSession(session, colorMetric) {
      this.session = session || null;
      this.colorMetric = colorMetric || this.colorMetric;
      this.activeIndex = 0;

      const legend = this.rebuildRoute(this.colorMetric);
      this.updateMarkers();
      if (this.session) {
        this.fitToRoute(true);
      }
      return legend;
    }

    setColorMetric(metric) {
      this.colorMetric = metric;
      return this.rebuildRoute(metric);
    }

    ensureRouteLayers() {
      if (!this.map || !this.styleLoaded) return;

      const existingSource = this.map.getSource(SOURCE_ID);
      if (existingSource) {
        existingSource.setData(this.routeGeoJson);
      } else {
        this.map.addSource(SOURCE_ID, {
          type: 'geojson',
          data: this.routeGeoJson
        });
      }

      if (!this.map.getLayer(LAYER_CASING_ID)) {
        this.map.addLayer({
          id: LAYER_CASING_ID,
          type: 'line',
          source: SOURCE_ID,
          layout: {
            'line-join': 'round',
            'line-cap': 'round'
          },
          paint: {
            'line-color': 'rgba(10, 11, 13, 0.72)',
            'line-width': 6,
            'line-opacity': 0.8
          }
        });
      }

      if (!this.map.getLayer(LAYER_LINE_ID)) {
        this.map.addLayer({
          id: LAYER_LINE_ID,
          type: 'line',
          source: SOURCE_ID,
          layout: {
            'line-join': 'round',
            'line-cap': 'round'
          },
          paint: {
            'line-color': ['get', 'color'],
            'line-width': 3.2,
            'line-opacity': 0.95
          }
        });
      }
    }

    getMetricValue(row, metricKey) {
      if (metricKey === 'abs_roll_deg') {
        return Math.abs(row[IMU_MAPPING.rollAxis] || 0);
      }
      const v = row[metricKey];
      return Number.isFinite(v) ? v : 0;
    }

    rebuildRoute(metricKey) {
      const emptyLegend = {
        visible: false,
        minLabel: '',
        maxLabel: '',
        cssGradient: COLOR_GRADIENT_CSS
      };

      if (!this.session || this.session.validGpsIndices.length === 0) {
        this.validPoints = [];
        this.bounds = null;
        this.routeGeoJson = { type: 'FeatureCollection', features: [] };
        this.ensureRouteLayers();
        return emptyLegend;
      }

      const rows = this.session.rows;
      const indices = this.session.validGpsIndices;
      const meta = ROUTE_COLOR_OPTIONS.find((o) => o.key === metricKey) || ROUTE_COLOR_OPTIONS[1];

      let minVal = Infinity;
      let maxVal = -Infinity;
      let minLat = Infinity;
      let maxLat = -Infinity;
      let minLon = Infinity;
      let maxLon = -Infinity;

      const validPoints = new Array(indices.length);
      for (let k = 0; k < indices.length; k += 1) {
        const idx = indices[k];
        const row = rows[idx];
        validPoints[k] = { idx, lat: row.lat, lon: row.lon };

        if (row.lat < minLat) minLat = row.lat;
        if (row.lat > maxLat) maxLat = row.lat;
        if (row.lon < minLon) minLon = row.lon;
        if (row.lon > maxLon) maxLon = row.lon;

        const val = this.getMetricValue(row, meta.key);
        if (val < minVal) minVal = val;
        if (val > maxVal) maxVal = val;
      }

      this.validPoints = validPoints;
      this.bounds = [
        [minLon, minLat],
        [maxLon, maxLat]
      ];

      const span = maxVal - minVal;
      const features = [];

      for (let k = 0; k < validPoints.length - 1; k += 1) {
        const p1 = validPoints[k];
        const p2 = validPoints[k + 1];
        if (p1.lat === p2.lat && p1.lon === p2.lon) {
          continue;
        }
        const v = this.getMetricValue(rows[p1.idx], meta.key);
        const color = span > 0 ? interpolateColor((v - minVal) / span) : '#5b9bd5';
        features.push({
          type: 'Feature',
          properties: { color },
          geometry: {
            type: 'LineString',
            coordinates: [
              [p1.lon, p1.lat],
              [p2.lon, p2.lat]
            ]
          }
        });
      }

      this.routeGeoJson = {
        type: 'FeatureCollection',
        features
      };
      this.ensureRouteLayers();

      return {
        visible: true,
        minLabel: `${minVal.toFixed(meta.decimals)} ${meta.unit}`,
        maxLabel: `${maxVal.toFixed(meta.decimals)} ${meta.unit}`,
        cssGradient: COLOR_GRADIENT_CSS
      };
    }

    clearMarkers() {
      if (this.startMarker) {
        this.startMarker.remove();
        this.startMarker = null;
      }
      if (this.endMarker) {
        this.endMarker.remove();
        this.endMarker = null;
      }
      if (this.activeMarker) {
        this.activeMarker.remove();
        this.activeMarker = null;
      }
    }

    updateMarkers() {
      if (!this.map) return;

      if (this.startMarker) {
        this.startMarker.remove();
        this.startMarker = null;
      }
      if (this.endMarker) {
        this.endMarker.remove();
        this.endMarker = null;
      }

      if (this.validPoints.length > 0) {
        const first = this.validPoints[0];
        const last = this.validPoints[this.validPoints.length - 1];

        this.startMarker = new window.maplibregl.Marker({ element: createEl('route-marker-start') })
          .setLngLat([first.lon, first.lat])
          .addTo(this.map);

        if (last.lat !== first.lat || last.lon !== first.lon) {
          this.endMarker = new window.maplibregl.Marker({ element: createEl('route-marker-end') })
            .setLngLat([last.lon, last.lat])
            .addTo(this.map);
        }
      }

      this.setActiveIndex(this.activeIndex);
    }

    setActiveIndex(idx) {
      this.activeIndex = idx;
      if (!this.map || !this.session) {
        if (this.activeMarker) {
          this.activeMarker.getElement().style.display = 'none';
        }
        return;
      }

      const row = this.session.rows[idx];
      if (!hasValidGpsFix(row)) {
        if (this.activeMarker) {
          this.activeMarker.getElement().style.display = 'none';
        }
        return;
      }

      if (!this.activeMarker) {
        this.activeMarker = new window.maplibregl.Marker({ element: createEl('route-marker-active') })
          .setLngLat([row.lon, row.lat])
          .addTo(this.map);
      } else {
        this.activeMarker.getElement().style.display = 'block';
        this.activeMarker.setLngLat([row.lon, row.lat]);
      }
    }

    fitToRoute(instant) {
      if (!this.map || !this.bounds) return;
      const [[minLon, minLat], [maxLon, maxLat]] = this.bounds;
      if (minLon === maxLon && minLat === maxLat) {
        this.map.jumpTo({ center: [minLon, minLat], zoom: 18 });
        return;
      }
      this.map.fitBounds(this.bounds, {
        padding: 48,
        maxZoom: 19,
        duration: instant ? 0 : 400
      });
    }

    handleMapClick(evt) {
      if (!this.map || this.validPoints.length === 0) return;

      const clickLon = evt.lngLat.lng;
      const clickLat = evt.lngLat.lat;
      const cosLat = Math.cos((clickLat * Math.PI) / 180);

      let best = null;
      let bestDistSq = Infinity;
      for (let k = 0; k < this.validPoints.length; k += 1) {
        const pt = this.validPoints[k];
        const dx = (pt.lon - clickLon) * cosLat;
        const dy = pt.lat - clickLat;
        const dSq = dx * dx + dy * dy;
        if (dSq < bestDistSq) {
          bestDistSq = dSq;
          best = pt;
        }
      }

      if (!best) return;
      const projected = this.map.project([best.lon, best.lat]);
      const pxDx = projected.x - evt.point.x;
      const pxDy = projected.y - evt.point.y;
      if (pxDx * pxDx + pxDy * pxDy <= CLICK_SNAP_RADIUS_PX * CLICK_SNAP_RADIUS_PX) {
        this.onSelectIndex(best.idx);
      }
    }
  }
