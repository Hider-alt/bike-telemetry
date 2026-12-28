import { num as formatNum } from '../core/formatters.js';
import { hasValidGpsFix } from '../core/parser.js';
import { AppIcon } from './AppIcon.js';
import { SegmentedControl } from './SegmentedControl.js';

const { ref, computed, watch, onMounted, onBeforeUnmount, nextTick } = Vue;

function getNativeFullscreenElement() {
  return document.fullscreenElement || document.webkitFullscreenElement || null;
}

export const TelemetryMapPanel = {
    name: 'TelemetryMapPanel',
    components: {
      AppIcon,
      SegmentedControl
    },
    props: {
      stats: {
        type: Object,
        required: true
      },
      activeRow: {
        type: Object,
        required: true
      },
      basemaps: {
        type: Array,
        required: true
      },
      activeBasemap: {
        type: String,
        required: true
      },
      routeColorOptions: {
        type: Array,
        required: true
      },
      routeColorMetric: {
        type: String,
        required: true
      },
      routeLegend: {
        type: Object,
        required: true
      }
    },
    emits: [
      'mount-map',
      'unmount-map',
      'resize-map',
      'update:activeBasemap',
      'update:routeColorMetric',
      'fit-route'
    ],
    setup(props, { emit }) {
      const panelEl = ref(null);
      const mapEl = ref(null);
      const nativeFullscreen = ref(false);
      const fallbackFullscreen = ref(false);
      let prevBodyOverflow = '';
      let resizeTimer = null;

      const isFullscreen = computed(() => nativeFullscreen.value || fallbackFullscreen.value);

      const basemapOptions = computed(() =>
        props.basemaps.map((bm) => ({ value: bm.id, label: bm.label }))
      );

      const activeHasValidFix = computed(() => hasValidGpsFix(props.activeRow));

      function scheduleMapResize() {
        nextTick(() => {
          emit('resize-map');
          if (resizeTimer) clearTimeout(resizeTimer);
          resizeTimer = setTimeout(() => {
            emit('resize-map');
          }, 120);
        });
      }

      function syncNativeFullscreen() {
        const fsEl = getNativeFullscreenElement();
        const isNative = Boolean(fsEl && panelEl.value && fsEl === panelEl.value);
        nativeFullscreen.value = isNative;
        if (isNative) {
          fallbackFullscreen.value = false;
        }
      }

      async function enterFullscreen() {
        const el = panelEl.value;
        if (!el) return;

        const canUseNative =
          document.fullscreenEnabled !== false &&
          document.webkitFullscreenEnabled !== false;
        const requestFn = el.requestFullscreen || el.webkitRequestFullscreen;

        if (canUseNative && typeof requestFn === 'function') {
          let timeoutId = null;
          try {
            const result = requestFn.call(el);
            if (result && typeof result.then === 'function') {
              // Guard against embedded webviews whose requestFullscreen() promise never settles
              await Promise.race([
                result,
                new Promise((resolve) => {
                  timeoutId = setTimeout(resolve, 200);
                })
              ]);
            }
            if (timeoutId !== null) clearTimeout(timeoutId);
            await nextTick();
            if (getNativeFullscreenElement() === el) {
              nativeFullscreen.value = true;
              fallbackFullscreen.value = false;
              return;
            }
          } catch (_err) {
            if (timeoutId !== null) clearTimeout(timeoutId);
            // Fall back to CSS viewport fullscreen when native Fullscreen API is blocked
          }
        }
        fallbackFullscreen.value = true;
      }

      async function exitFullscreen() {
        if (nativeFullscreen.value) {
          const exitFn = document.exitFullscreen || document.webkitExitFullscreen;
          if (typeof exitFn === 'function') {
            try {
              const result = exitFn.call(document);
              if (result && typeof result.then === 'function') {
                await result;
              }
            } catch (_err) {
              // Ignore exit rejection
            }
          }
        }
        fallbackFullscreen.value = false;
      }

      function toggleFullscreen() {
        if (isFullscreen.value) {
          exitFullscreen();
        } else {
          enterFullscreen();
        }
      }

      function onKeyDown(evt) {
        if (evt.key === 'Escape' && fallbackFullscreen.value) {
          fallbackFullscreen.value = false;
        }
      }

      watch(fallbackFullscreen, (active) => {
        if (active) {
          prevBodyOverflow = document.body.style.overflow;
          document.body.style.overflow = 'hidden';
        } else {
          document.body.style.overflow = prevBodyOverflow;
        }
      });

      watch(isFullscreen, () => {
        scheduleMapResize();
      });

      onMounted(() => {
        document.addEventListener('fullscreenchange', syncNativeFullscreen);
        document.addEventListener('webkitfullscreenchange', syncNativeFullscreen);
        window.addEventListener('keydown', onKeyDown);
        emit('mount-map', mapEl.value);
      });

      onBeforeUnmount(() => {
        if (resizeTimer) clearTimeout(resizeTimer);
        document.removeEventListener('fullscreenchange', syncNativeFullscreen);
        document.removeEventListener('webkitfullscreenchange', syncNativeFullscreen);
        window.removeEventListener('keydown', onKeyDown);
        if (fallbackFullscreen.value) {
          document.body.style.overflow = prevBodyOverflow;
        }
        emit('unmount-map');
      });

      return {
        panelEl,
        mapEl,
        isFullscreen,
        fallbackFullscreen,
        basemapOptions,
        activeHasValidFix,
        toggleFullscreen,
        formatNum
      };
    },
    template: `
      <section
        ref="panelEl"
        class="map-panel bg-surface border border-border rounded-md overflow-hidden flex flex-col"
        :class="{ 'is-map-fullscreen': fallbackFullscreen }"
      >
        <div class="px-3 py-2 border-b border-border flex flex-wrap items-center justify-between gap-2 shrink-0">
          <div class="flex items-center gap-3 min-w-0">
            <h2 class="text-[12px] font-medium uppercase tracking-wider text-text-secondary">Percorso GNSS</h2>
            <span class="text-[11px] text-text-muted mono-num">
              {{ stats.validGpsCount }}/{{ stats.rowCount }} fix validi
              <template v-if="stats.validGpsCount > 0">
                · {{ formatNum(activeRow.lat, 6) }}, {{ formatNum(activeRow.lon, 6) }}
              </template>
            </span>
          </div>

          <div class="flex flex-wrap items-center gap-2">
            <!-- Route Color Metric Selector -->
            <div class="flex items-center gap-1.5">
              <label for="bt-route-metric" class="text-[11px] text-text-muted">Colore:</label>
              <select
                id="bt-route-metric"
                :value="routeColorMetric"
                class="px-2 py-1 rounded bg-surface-alt border border-border text-[11px] text-text"
                @change="$emit('update:routeColorMetric', $event.target.value)"
              >
                <option
                  v-for="opt in routeColorOptions"
                  :key="opt.key"
                  :value="opt.key"
                  :disabled="opt.requiresCan && !stats.hasCanData"
                >{{ opt.label }}{{ opt.requiresCan && !stats.hasCanData ? ' (dati assenti)' : '' }}</option>
              </select>
            </div>

            <!-- Color scale legend -->
            <div v-if="routeLegend.visible" class="hidden md:flex items-center gap-1.5 text-[10px] mono-num text-text-muted pl-1">
              <span>{{ routeLegend.minLabel }}</span>
              <div class="w-16 h-1.5 rounded-sm" :style="{ background: routeLegend.cssGradient }"></div>
              <span>{{ routeLegend.maxLabel }}</span>
            </div>

            <!-- Basemap Switcher -->
            <segmented-control
              :options="basemapOptions"
              :model-value="activeBasemap"
              aria-label="Mappa di base"
              @update:model-value="$emit('update:activeBasemap', $event)"
            />

            <button
              type="button"
              class="px-2 py-1 rounded border border-border text-[11px] text-text-secondary hover:text-text hover:bg-surface-hover disabled:opacity-40"
              title="Centra la mappa sul percorso"
              :disabled="stats.validGpsCount === 0"
              @click="$emit('fit-route')"
            >Centra</button>

            <button
              type="button"
              class="px-2 py-1 rounded border border-border text-[11px] text-text-secondary hover:text-text hover:bg-surface-hover inline-flex items-center gap-1.5"
              :title="isFullscreen ? 'Esci da schermo intero (Esc)' : 'Metti la mappa a schermo intero'"
              :aria-label="isFullscreen ? 'Esci da mappa a schermo intero' : 'Apri mappa a schermo intero'"
              :aria-pressed="isFullscreen"
              @click="toggleFullscreen"
            >
              <app-icon :name="isFullscreen ? 'compress' : 'expand'" extra-class="w-3 h-3" />
              <span>{{ isFullscreen ? 'Esci' : 'Schermo intero' }}</span>
            </button>
          </div>
        </div>

        <div
          class="map-viewport relative w-full"
          :class="isFullscreen ? 'flex-1 min-h-0' : 'h-[360px] lg:h-[400px]'"
        >
          <div ref="mapEl" class="w-full h-full"></div>

          <div
            v-if="stats.validGpsCount === 0"
            class="absolute inset-0 flex items-center justify-center bg-bg/85 text-text-muted text-[12px]"
          >
            Nessun punto GNSS valido (<code class="mono-num">gps_valid=1</code>, coordinate ≠ 0) in questa sessione.
          </div>
          <div
            v-else-if="!activeHasValidFix"
            class="absolute bottom-2 left-2 px-2 py-1 rounded bg-surface/90 border border-border text-[11px] text-[#e0a458]"
          >
            Campione corrente senza fix GPS valido
          </div>
        </div>
      </section>
    `
  };
