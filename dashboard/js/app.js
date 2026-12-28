import * as config from './core/config.js';
import * as parser from './core/parser.js';
import * as fmt from './core/formatters.js';
import * as chartConfigs from './visualizers/chart-configs.js';
import { TelemetryMap } from './visualizers/map-controller.js';
import { TelemetryCharts } from './visualizers/chart-manager.js';
import { ReplayHeader } from './components/ReplayHeader.js';
import { StateBanner } from './components/StateBanner.js';
import { TelemetryMapPanel } from './components/TelemetryMapPanel.js';
import { ImuAttitudeCard } from './components/ImuAttitudeCard.js';
import { AccelCard } from './components/AccelCard.js';
import { ChartCard } from './components/ChartCard.js';
import { DiagnosticsPanel } from './components/DiagnosticsPanel.js';

const { createApp, ref, computed, watch, onMounted, onBeforeUnmount } = Vue;

const TABLE_HALF_WINDOW = 20;
const CHART_SYNC_INTERVAL_MS = 45;

const app = createApp({
    components: {
      ReplayHeader,
      StateBanner,
      TelemetryMapPanel,
      ImuAttitudeCard,
      AccelCard,
      ChartCard,
      DiagnosticsPanel
    },
    setup() {
      let currentSession = null;
      let mapManager = null;
      let chartManager = null;
      let rafId = null;
      let lastFrameTime = 0;
      let replayRelMs = 0;
      let lastChartSyncWall = 0;
      let sessionRequestId = 0;

      // UI state
      const diagnosticsOpen = ref(false);
      const fileInput = ref(null);

      const selectedFilename = ref('');
      const loadingSession = ref(false);
      const sessionError = ref('');
      const hasSession = ref(false);
      const sessionVersion = ref(0);
      const rowCount = ref(0);
      const sessionStats = ref({ ...config.EMPTY_STATS });

      const imuOffsetMode = ref('raw'); // raw | initial | mean
      const accelUnit = ref('g'); // g | ms2
      const accelSmooth = ref(1); // 1 | 3 | 5
      const accelShowVertical = ref(false);

      const activeIndex = ref(0);
      const activeRow = ref({ ...config.EMPTY_ROW });

      const isPlaying = ref(false);
      const playbackSpeed = ref(1);
      const replaySpeeds = config.REPLAY_SPEEDS;
      const isZoomed = ref(false);

      const basemaps = config.BASEMAPS;
      const activeBasemap = ref(config.loadBasemapId());
      const routeColorOptions = config.ROUTE_COLOR_OPTIONS;
      const routeColorMetric = ref('can_speed_kmh');
      const routeLegend = ref({
        visible: false,
        minLabel: '',
        maxLabel: '',
        cssGradient: config.COLOR_GRADIENT_CSS
      });

      const mainCharts = chartConfigs.MAIN_CHARTS;
      const diagnosticCharts = chartConfigs.DIAGNOSTIC_CHARTS;

      // Windowed CSV rows around activeIndex (renders at most ~41 rows)
      const rawWindowStart = computed(() => {
        if (!hasSession.value) return 0;
        return Math.max(0, activeIndex.value - TABLE_HALF_WINDOW);
      });
      const rawWindowEnd = computed(() => {
        if (!hasSession.value) return 0;
        return Math.min(rowCount.value, rawWindowStart.value + TABLE_HALF_WINDOW * 2 + 1);
      });
      const rawWindowRows = computed(() => {
        if (!hasSession.value || !currentSession) return [];
        return currentSession.rows.slice(rawWindowStart.value, rawWindowEnd.value);
      });

      function getChartBadge(def) {
        return def.getBadge ? def.getBadge(sessionStats.value) : '';
      }

      function getChartReadouts(def) {
        if (!hasSession.value || !def.getReadouts) return [];
        return def.getReadouts(activeRow.value, sessionStats.value, fmt);
      }

      function isChartUnavailable(def) {
        return Boolean(def.requiresCan && !sessionStats.value.hasCanData);
      }

      function ensureManagers() {
        if (!mapManager) {
          mapManager = new TelemetryMap({
            basemapId: activeBasemap.value,
            onSelectIndex: (idx) => {
              pause();
              applyActiveIndex(idx);
            }
          });
        }
        if (!chartManager) {
          chartManager = new TelemetryCharts({
            getContext: () => ({
              imuOffsetMode: imuOffsetMode.value,
              accelUnit: accelUnit.value,
              accelSmooth: accelSmooth.value,
              accelShowVertical: accelShowVertical.value
            }),
            onPointerIndex: (idx) => {
              if (!isPlaying.value) {
                applyActiveIndex(idx, { fromChart: true });
              }
            },
            onZoomChange: (zoomed) => {
              isZoomed.value = zoomed;
            }
          });
        }
      }

      function applyActiveIndex(idx, options) {
        if (!currentSession || currentSession.rows.length === 0) return;
        const clamped = Math.max(0, Math.min(currentSession.rows.length - 1, idx));
        const opts = options || {};

        if (clamped === activeIndex.value && !opts.force) return;
        activeIndex.value = clamped;
        const row = currentSession.rows[clamped];
        activeRow.value = row;

        if (!opts.keepReplayClock) {
          replayRelMs = row.relMs;
        }
        if (mapManager) {
          mapManager.setActiveIndex(clamped);
        }
        if (!opts.fromChart && chartManager) {
          chartManager.showPointerAt(clamped, Boolean(opts.force));
        }
      }

      function pause() {
        isPlaying.value = false;
        if (rafId !== null) {
          cancelAnimationFrame(rafId);
          rafId = null;
        }
      }

      function stepReplay(now) {
        if (!isPlaying.value || !currentSession) return;
        const dt = Math.min(100, now - lastFrameTime);
        lastFrameTime = now;

        replayRelMs += dt * playbackSpeed.value;
        const duration = currentSession.stats.durationMs;

        if (replayRelMs >= duration) {
          replayRelMs = duration;
          applyActiveIndex(currentSession.rows.length - 1, { keepReplayClock: true });
          pause();
          return;
        }

        const idx = parser.findIndexByRelMs(currentSession.relMsArr, replayRelMs);
        const updateCharts = now - lastChartSyncWall >= CHART_SYNC_INTERVAL_MS;
        if (idx !== activeIndex.value) {
          activeIndex.value = idx;
          activeRow.value = currentSession.rows[idx];
          if (mapManager) {
            mapManager.setActiveIndex(idx);
          }
          if (updateCharts && chartManager) {
            chartManager.showPointerAt(idx);
            lastChartSyncWall = now;
          }
        }

        rafId = requestAnimationFrame(stepReplay);
      }

      function togglePlay() {
        if (!currentSession || currentSession.rows.length < 2) return;
        if (isPlaying.value) {
          pause();
          return;
        }
        if (activeIndex.value >= currentSession.rows.length - 1) {
          replayRelMs = 0;
          applyActiveIndex(0, { force: true, keepReplayClock: true });
        } else {
          replayRelMs = currentSession.rows[activeIndex.value].relMs;
        }
        isPlaying.value = true;
        lastFrameTime = performance.now();
        lastChartSyncWall = lastFrameTime;
        rafId = requestAnimationFrame(stepReplay);
      }

      function setPlaybackSpeed(spd) {
        playbackSpeed.value = spd;
      }

      function onScrub(rawValue) {
        pause();
        const idx = Number(rawValue);
        if (Number.isFinite(idx)) {
          applyActiveIndex(idx);
        }
      }

      function selectIndex(idx) {
        pause();
        applyActiveIndex(idx);
      }

      function tableJump(delta) {
        pause();
        applyActiveIndex(activeIndex.value + delta);
      }

      function resetChartZoom() {
        if (chartManager) {
          chartManager.resetZoom();
        }
      }

      function setBasemap(id) {
        activeBasemap.value = id;
        config.saveBasemapId(id);
        if (mapManager) {
          mapManager.setBasemap(id);
        }
      }

      function fitMapToRoute() {
        if (mapManager) {
          mapManager.fitToRoute(false);
        }
      }

      function onResizeMap() {
        if (mapManager) {
          mapManager.resize();
        }
      }

      function onMountMap(el) {
        ensureManagers();
        mapManager.init(el, activeBasemap.value);
        if (currentSession) {
          const legend = mapManager.setSession(currentSession, routeColorMetric.value);
          if (legend) {
            routeLegend.value = legend;
          }
          mapManager.setActiveIndex(activeIndex.value);
        }
      }

      function onUnmountMap() {
        if (mapManager) {
          mapManager.destroy();
        }
      }

      function onMountChart(payload) {
        if (!payload || !payload.id || !payload.el) return;
        ensureManagers();
        chartManager.registerChart(payload.id, payload.el);
      }

      function onUnmountChart(id) {
        if (chartManager && id) {
          chartManager.unregisterChart(id);
        }
      }

      function getSession() {
        return currentSession;
      }

      function clearSessionState() {
        currentSession = null;
        sessionVersion.value += 1;
        hasSession.value = false;
        rowCount.value = 0;
        sessionStats.value = { ...config.EMPTY_STATS };
        activeIndex.value = 0;
        activeRow.value = { ...config.EMPTY_ROW };
        replayRelMs = 0;
        if (mapManager) {
          const legend = mapManager.setSession(null, routeColorMetric.value);
          if (legend) {
            routeLegend.value = legend;
          }
        }
        if (chartManager) {
          chartManager.setSession(null);
        }
      }

      function openFilePicker() {
        if (fileInput.value) {
          fileInput.value.click();
        }
      }

      function onFileInputChange(evt) {
        const input = evt && evt.target;
        const file = input && input.files ? input.files[0] : null;
        if (input) {
          input.value = '';
        }
        if (file) {
          loadCsvFile(file);
        }
      }

      function isCsvFile(file) {
        if (!file || typeof file.name !== 'string') return false;
        return file.name.toLowerCase().endsWith('.csv') || file.type === 'text/csv';
      }

      async function loadCsvFile(file) {
        pause();
        ensureManagers();

        if (!isCsvFile(file)) {
          sessionRequestId += 1;
          selectedFilename.value = file && file.name ? file.name : '';
          loadingSession.value = false;
          clearSessionState();
          sessionError.value = 'Seleziona un file con estensione .csv.';
          return;
        }

        const requestId = ++sessionRequestId;
        selectedFilename.value = file.name;
        loadingSession.value = true;
        sessionError.value = '';
        clearSessionState();

        try {
          const csvText = await file.text();
          if (requestId !== sessionRequestId) return;

          const parsed = parser.parseCsv(csvText);

          // Fall back to GPS speed if current route color metric requires CAN
          const currentMetric = routeColorOptions.find((o) => o.key === routeColorMetric.value);
          if (!parsed.stats.hasCanData && currentMetric && currentMetric.requiresCan) {
            routeColorMetric.value = 'gps_speed_kmh';
          }

          currentSession = parsed;
          sessionVersion.value += 1;
          sessionStats.value = parsed.stats;
          rowCount.value = parsed.stats.rowCount;
          activeIndex.value = 0;
          activeRow.value = parsed.rows[0];
          replayRelMs = 0;
          chartManager.setSession(parsed);

          loadingSession.value = false;
          hasSession.value = true;
        } catch (err) {
          if (requestId !== sessionRequestId) return;
          loadingSession.value = false;
          hasSession.value = false;
          sessionError.value = (err && err.message) || 'Errore sconosciuto durante il caricamento.';
        }
      }

      function toggleDiagnostics() {
        diagnosticsOpen.value = !diagnosticsOpen.value;
      }

      watch(imuOffsetMode, () => {
        if (chartManager && currentSession && hasSession.value) {
          chartManager.refreshChart('attitude');
        }
      });

      watch([accelUnit, accelSmooth, accelShowVertical], () => {
        if (chartManager && currentSession && hasSession.value) {
          chartManager.refreshChart('accel');
        }
      });

      watch(routeColorMetric, (metric) => {
        if (mapManager && currentSession && hasSession.value) {
          const legend = mapManager.setColorMetric(metric);
          if (legend) {
            routeLegend.value = legend;
          }
        }
      });

      function onWindowResize() {
        if (mapManager) mapManager.resize();
        if (chartManager) chartManager.resizeAll();
      }

      function onKeyDown(evt) {
        if (evt.code !== 'Space') return;
        const tag = (evt.target && evt.target.tagName) || '';
        if (tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT' || tag === 'BUTTON') {
          return;
        }
        if (hasSession.value) {
          evt.preventDefault();
          togglePlay();
        }
      }

      onMounted(() => {
        window.addEventListener('resize', onWindowResize);
        window.addEventListener('keydown', onKeyDown);
      });

      onBeforeUnmount(() => {
        pause();
        window.removeEventListener('resize', onWindowResize);
        window.removeEventListener('keydown', onKeyDown);
        if (mapManager) mapManager.destroy();
        if (chartManager) chartManager.dispose();
      });

      return {
        diagnosticsOpen,
        fileInput,
        selectedFilename,
        loadingSession,
        sessionError,
        hasSession,
        sessionVersion,
        getSession,
        imuOffsetMode,
        accelUnit,
        accelSmooth,
        accelShowVertical,
        rowCount,
        sessionStats,
        activeIndex,
        activeRow,
        isPlaying,
        playbackSpeed,
        replaySpeeds,
        isZoomed,
        basemaps,
        activeBasemap,
        routeColorOptions,
        routeColorMetric,
        routeLegend,
        mainCharts,
        diagnosticCharts,
        rawWindowStart,
        rawWindowEnd,
        rawWindowRows,
        getChartBadge,
        getChartReadouts,
        isChartUnavailable,
        openFilePicker,
        onFileInputChange,
        togglePlay,
        setPlaybackSpeed,
        onScrub,
        selectIndex,
        tableJump,
        resetChartZoom,
        setBasemap,
        fitMapToRoute,
        onResizeMap,
        onMountMap,
        onUnmountMap,
        onMountChart,
        onUnmountChart,
        toggleDiagnostics
      };
    }
  });

app.mount('#app');
