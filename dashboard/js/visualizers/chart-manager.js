import { CHART_MAP } from './chart-configs.js';

export class TelemetryCharts {
    constructor(options) {
      this.onPointerIndex = (options && options.onPointerIndex) || function () {};
      this.onZoomChange = (options && options.onZoomChange) || function () {};
      this.getContext = (options && options.getContext) || (() => ({}));
      this.instances = new Map();
      this.session = null;
      this.zoomRange = { start: 0, end: 100 };
      this.suppressPointer = false;
      this.suppressZoom = false;
      this.activeIndex = 0;
      this.lastTipIndex = -1;
      this.elToChart = new Map();
      this.pendingResize = new Set();
      this.resizeRafId = null;
      this.resizeObserver = typeof window.ResizeObserver === 'function'
        ? new window.ResizeObserver((entries) => {
            for (let i = 0; i < entries.length; i += 1) {
              const chart = this.elToChart.get(entries[i].target);
              if (chart) this.pendingResize.add(chart);
            }
            this.flushPendingResizes();
          })
        : null;
    }

    flushPendingResizes() {
      if (this.resizeRafId !== null || this.pendingResize.size === 0) return;
      this.resizeRafId = window.requestAnimationFrame(() => {
        this.resizeRafId = null;
        this.pendingResize.forEach((chart) => {
          const dom = chart.getDom();
          if (!chart.isDisposed() && dom && dom.clientWidth > 0 && dom.clientHeight > 0) {
            chart.resize();
          }
        });
        this.pendingResize.clear();
      });
    }

    registerChart(id, el) {
      if (!el || !CHART_MAP.has(id)) return null;
      const existing = this.instances.get(id);
      if (existing) {
        if (existing.getDom() === el) {
          return existing;
        }
        this.unregisterChart(id);
      }

      const chart = window.echarts.init(el, null, { renderer: 'canvas' });
      this.elToChart.set(el, chart);
      if (this.resizeObserver) {
        this.resizeObserver.observe(el);
      }

      chart.on('updateAxisPointer', (evt) => {
        if (this.suppressPointer) return;
        const axesInfo = evt && evt.axesInfo;
        if (!axesInfo || axesInfo.length === 0) {
          this.hideOtherPointers(id);
          return;
        }
        const xInfo = axesInfo.find((info) => info && info.axisDim === 'x') || axesInfo[0];
        const val = xInfo && xInfo.value;
        if (typeof val === 'number' && Number.isFinite(val)) {
          this.onPointerIndex(val);
          if (val !== this.lastTipIndex) {
            this.activeIndex = val;
            this.lastTipIndex = val;
            this.syncOtherPointers(id, val);
          }
        }
      });

      chart.on('globalout', () => {
        if (this.suppressPointer) return;
        this.hideOtherPointers(id);
      });

      chart.on('datazoom', (evt) => {
        if (this.suppressZoom) return;
        let start = null;
        let end = null;
        if (evt.batch && evt.batch.length > 0) {
          start = evt.batch[0].start;
          end = evt.batch[0].end;
        } else if (typeof evt.start === 'number' && typeof evt.end === 'number') {
          start = evt.start;
          end = evt.end;
        }
        if (start !== null && end !== null) {
          this.zoomRange = { start, end };
          this.syncOtherZoom(id, start, end);
          this.onZoomChange(start > 0.1 || end < 99.9);
        }
      });

      this.instances.set(id, chart);

      if (this.session) {
        this.renderChart(id);
        this.syncSinglePointer(chart, this.activeIndex);
      }
      return chart;
    }

    unregisterChart(id) {
      const existing = this.instances.get(id);
      if (!existing) return;
      const dom = existing.getDom();
      if (dom) {
        if (this.resizeObserver) {
          this.resizeObserver.unobserve(dom);
        }
        this.elToChart.delete(dom);
      }
      this.pendingResize.delete(existing);
      existing.dispose();
      this.instances.delete(id);
    }

    setSession(session) {
      this.session = session || null;
      this.zoomRange = { start: 0, end: 100 };
      this.activeIndex = 0;
      this.lastTipIndex = -1;
      this.onZoomChange(false);
      this.renderAll();
    }

    renderChart(id) {
      const chart = this.instances.get(id);
      const def = CHART_MAP.get(id);
      if (!chart || !def) return;

      if (!this.session || (def.requiresCan && !this.session.stats.hasCanData)) {
        chart.clear();
        return;
      }

      const option = def.buildOption(this.session, this.getContext());
      this.applyOption(chart, option);
    }

    refreshChart(id) {
      const chart = this.instances.get(id);
      if (!chart || !this.session) return;
      this.renderChart(id);
      this.syncSinglePointer(chart, this.activeIndex);
    }

    renderAll() {
      this.instances.forEach((_chart, id) => {
        this.renderChart(id);
      });
    }

    applyOption(chart, option) {
      this.suppressZoom = true;
      option.dataZoom[0].start = this.zoomRange.start;
      option.dataZoom[0].end = this.zoomRange.end;
      if (option.dataZoom[1]) {
        option.dataZoom[1].start = this.zoomRange.start;
        option.dataZoom[1].end = this.zoomRange.end;
      }
      chart.setOption(option, true);
      this.suppressZoom = false;
    }

    dispatchPointer(chart, index) {
      if (!chart || chart.isDisposed() || !this.session) return;
      try {
        chart.dispatchAction({
          type: 'updateAxisPointer',
          currTrigger: 'mousemove',
          seriesIndex: 0,
          dataIndex: index
        });
      } catch (_err) {
        // Ignore if chart is empty or cleared
      }
    }

    syncSinglePointer(chart, index) {
      if (!chart || !this.session) return;
      this.suppressPointer = true;
      try {
        this.dispatchPointer(chart, index);
      } finally {
        this.suppressPointer = false;
      }
    }

    syncOtherPointers(sourceId, index) {
      if (!this.session) return;
      this.suppressPointer = true;
      try {
        this.instances.forEach((chart, id) => {
          if (id !== sourceId) {
            this.dispatchPointer(chart, index);
          }
        });
      } finally {
        this.suppressPointer = false;
      }
    }

    hideOtherPointers(sourceId) {
      this.lastTipIndex = -1;
      this.suppressPointer = true;
      try {
        this.instances.forEach((chart, id) => {
          if (id === sourceId || chart.isDisposed()) return;
          try {
            chart.dispatchAction({
              type: 'hideTip'
            });
            chart.dispatchAction({
              type: 'updateAxisPointer',
              currTrigger: 'leave'
            });
          } catch (_err) {
            // Ignore if chart is empty or cleared
          }
        });
      } finally {
        this.suppressPointer = false;
      }
    }

    syncOtherZoom(sourceId, start, end) {
      this.suppressZoom = true;
      try {
        this.instances.forEach((chart, id) => {
          if (id === sourceId || chart.isDisposed()) return;
          try {
            chart.dispatchAction({
              type: 'dataZoom',
              dataZoomIndex: 0,
              start,
              end
            });
          } catch (_err) {
            // Ignore uninitialized or cleared charts
          }
        });
      } finally {
        this.suppressZoom = false;
      }
    }

    showPointerAt(index, force) {
      this.activeIndex = index;
      if (!force && index === this.lastTipIndex) return;
      this.lastTipIndex = index;

      this.suppressPointer = true;
      try {
        this.instances.forEach((chart) => {
          this.dispatchPointer(chart, index);
        });
      } finally {
        this.suppressPointer = false;
      }
    }

    resetZoom() {
      this.zoomRange = { start: 0, end: 100 };
      this.suppressZoom = true;
      this.instances.forEach((chart) => {
        try {
          chart.dispatchAction({
            type: 'dataZoom',
            dataZoomIndex: 0,
            start: 0,
            end: 100
          });
        } catch (_err) {
          // Ignore uninitialized or cleared charts
        }
      });
      this.suppressZoom = false;
      this.onZoomChange(false);
    }

    resizeAll() {
      this.instances.forEach((chart) => {
        chart.resize();
      });
    }

    dispose() {
      if (this.resizeRafId !== null) {
        window.cancelAnimationFrame(this.resizeRafId);
        this.resizeRafId = null;
      }
      if (this.resizeObserver) {
        this.resizeObserver.disconnect();
      }
      this.pendingResize.clear();
      this.elToChart.clear();
      this.instances.forEach((chart) => chart.dispose());
      this.instances.clear();
    }
  }
