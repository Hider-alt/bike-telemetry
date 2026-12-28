import * as fmt from '../core/formatters.js';
import { AppIcon } from './AppIcon.js';
import { ChartCard } from './ChartCard.js';
import { RawDataTable } from './RawDataTable.js';

export const DiagnosticsPanel = {
    name: 'DiagnosticsPanel',
    components: {
      AppIcon,
      ChartCard,
      RawDataTable
    },
    props: {
      open: {
        type: Boolean,
        required: true
      },
      charts: {
        type: Array,
        required: true
      },
      activeRow: {
        type: Object,
        required: true
      },
      stats: {
        type: Object,
        required: true
      },
      rawWindowRows: {
        type: Array,
        required: true
      },
      rowCount: {
        type: Number,
        required: true
      },
      rawWindowStart: {
        type: Number,
        required: true
      },
      rawWindowEnd: {
        type: Number,
        required: true
      },
      activeIndex: {
        type: Number,
        required: true
      }
    },
    emits: ['toggle', 'mount-chart', 'unmount-chart', 'select-index', 'jump'],
    setup(props) {
      function readoutsFor(def) {
        return def.getReadouts ? def.getReadouts(props.activeRow, props.stats, fmt) : [];
      }

      return {
        readoutsFor
      };
    },
    template: `
      <section class="bg-surface border border-border rounded-md overflow-hidden">
        <button
          type="button"
          class="w-full px-3 py-2.5 flex items-center justify-between text-left hover:bg-surface-alt"
          :aria-expanded="open"
          @click="$emit('toggle')"
        >
          <div class="flex items-center gap-2 min-w-0">
            <app-icon
              name="chevron-right"
              :extra-class="open ? 'w-3.5 h-3.5 text-text-muted transition-transform rotate-90 shrink-0' : 'w-3.5 h-3.5 text-text-muted transition-transform shrink-0'"
            />
            <span class="text-[12px] font-medium uppercase tracking-wider text-text-secondary">
              Diagnostica &amp; Dati grezzi
            </span>
            <span class="text-[11px] text-text-muted truncate hidden sm:inline">
              Quaternioni, Yaw, flag GNSS e tabella CSV
            </span>
          </div>
          <span class="text-[11px] text-text-muted shrink-0">{{ open ? 'Comprimi' : 'Espandi' }}</span>
        </button>

        <div v-if="open" class="border-t border-border p-3 space-y-3">
          <div class="grid grid-cols-1 xl:grid-cols-2 gap-3">
            <chart-card
              v-for="chart in charts"
              :key="chart.id"
              :chart-id="chart.id"
              :title="chart.title"
              :unit="chart.unit"
              :size="chart.size"
              :span-full="Boolean(chart.spanFull)"
              variant="nested"
              :readouts="readoutsFor(chart)"
              @mount-chart="$emit('mount-chart', $event)"
              @unmount-chart="$emit('unmount-chart', $event)"
            />
          </div>

          <raw-data-table
            :rows="rawWindowRows"
            :total-count="rowCount"
            :window-start="rawWindowStart"
            :window-end="rawWindowEnd"
            :active-index="activeIndex"
            @select-index="$emit('select-index', $event)"
            @jump="$emit('jump', $event)"
          />
        </div>
      </section>
    `
  };
