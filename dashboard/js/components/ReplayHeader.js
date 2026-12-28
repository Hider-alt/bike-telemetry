import { elapsed as formatElapsed } from '../core/formatters.js';
import { AppIcon } from './AppIcon.js';
import { SegmentedControl } from './SegmentedControl.js';
import { KpiStrip } from './KpiStrip.js';

const { computed } = Vue;

export const ReplayHeader = {
    name: 'ReplayHeader',
    components: {
      AppIcon,
      SegmentedControl,
      KpiStrip
    },
    props: {
      selectedFilename: {
        type: String,
        default: ''
      },
      hasSession: {
        type: Boolean,
        default: false
      },
      loadingSession: {
        type: Boolean,
        default: false
      },
      sessionStats: {
        type: Object,
        required: true
      },
      rowCount: {
        type: Number,
        default: 0
      },
      activeIndex: {
        type: Number,
        default: 0
      },
      activeRow: {
        type: Object,
        required: true
      },
      isPlaying: {
        type: Boolean,
        default: false
      },
      playbackSpeed: {
        type: Number,
        default: 1
      },
      replaySpeeds: {
        type: Array,
        required: true
      },
      isZoomed: {
        type: Boolean,
        default: false
      }
    },
    emits: [
      'request-upload',
      'toggle-play',
      'scrub',
      'update:playbackSpeed',
      'reset-zoom'
    ],
    setup(props) {
      const speedOptions = computed(() =>
        props.replaySpeeds.map((spd) => ({ value: spd, label: `${spd}x` }))
      );

      return {
        speedOptions,
        formatElapsed
      };
    },
    template: `
      <header class="sticky top-0 z-20 bg-surface border-b border-border">
        <!-- Top Bar: CSV upload button, filename, replay controls, zoom reset -->
        <div class="min-h-12 px-3 py-1.5 flex flex-wrap items-center gap-x-2 gap-y-2 border-b border-border">
          <div class="flex items-center gap-2 min-w-0">
            <button
              type="button"
              class="inline-flex items-center gap-1.5 px-2.5 py-1 rounded border border-border-strong bg-surface-alt hover:bg-surface-hover text-text text-[12px] font-medium disabled:opacity-40 shrink-0 whitespace-nowrap"
              title="Carica file CSV locale"
              :disabled="loadingSession"
              @click="$emit('request-upload')"
            >
              <app-icon name="upload" extra-class="w-3.5 h-3.5 text-accent" />
              <span>Carica CSV</span>
            </button>

            <div class="min-w-0">
              <div class="flex items-center gap-2 min-w-0">
                <h1 class="text-[13px] font-medium mono-num truncate">
                  {{ selectedFilename || 'Bike Telemetry' }}
                </h1>
                <span
                  v-if="hasSession"
                  class="text-[10px] px-1.5 py-0.5 rounded border border-border text-text-secondary mono-num shrink-0"
                >{{ sessionStats.schema }}</span>
                <span
                  v-if="hasSession && !sessionStats.hasCanData"
                  class="text-[10px] px-1.5 py-0.5 rounded border border-[#4a3e28] text-[#e0a458] shrink-0"
                >CAN assente</span>
                <span
                  v-if="hasSession"
                  class="text-[11px] text-text-muted mono-num hidden xl:inline shrink-0"
                >{{ sessionStats.rowCount }} campioni</span>
              </div>
            </div>
          </div>

          <!-- Replay Controls -->
          <div class="flex flex-wrap sm:flex-nowrap items-center gap-1.5 flex-1 min-w-[220px] max-w-[720px] sm:ml-auto">
            <button
              type="button"
              class="w-7 h-7 flex items-center justify-center rounded border border-border text-text hover:bg-surface-hover disabled:opacity-40 disabled:cursor-not-allowed shrink-0"
              :title="isPlaying ? 'Pausa (Spazio)' : 'Riproduci (Spazio)'"
              :aria-label="isPlaying ? 'Pausa sessione' : 'Riproduci sessione'"
              :disabled="!hasSession"
              @click="$emit('toggle-play')"
            >
              <app-icon :name="isPlaying ? 'pause' : 'play'" :extra-class="isPlaying ? 'w-3.5 h-3.5' : 'w-3.5 h-3.5 ml-0.5'" />
            </button>

            <span class="mono-num text-[11px] text-text w-[48px] text-right shrink-0">
              {{ hasSession ? formatElapsed(activeRow.relMs) : '00:00.0' }}
            </span>

            <input
              type="range"
              class="timeline-slider flex-1 min-w-[72px]"
              aria-label="Timeline di riproduzione"
              :min="0"
              :max="Math.max(0, rowCount - 1)"
              :value="activeIndex"
              :disabled="!hasSession"
              @input="$emit('scrub', $event.target.value)"
            />

            <span class="mono-num text-[11px] text-text-muted w-[48px] shrink-0">
              {{ hasSession ? formatElapsed(sessionStats.durationMs) : '00:00.0' }}
            </span>

            <segmented-control
              :options="speedOptions"
              :model-value="playbackSpeed"
              :disabled="!hasSession"
              :mono="true"
              aria-label="Velocità di riproduzione"
              @update:model-value="$emit('update:playbackSpeed', $event)"
            />

            <button
              type="button"
              class="px-2 py-1 rounded border border-border text-[11px] text-text-secondary hover:text-text hover:bg-surface-hover disabled:opacity-40 shrink-0 whitespace-nowrap"
              :disabled="!isZoomed"
              title="Ripristina zoom grafici"
              @click="$emit('reset-zoom')"
            >Reset zoom</button>
          </div>
        </div>

        <kpi-strip
          v-if="hasSession"
          :stats="sessionStats"
          :active-row="activeRow"
        />
      </header>
    `
  };
