import { num as formatNum } from '../core/formatters.js';

const TABLE_COLUMNS = Object.freeze([
    { key: 'timestamp_ms', label: 'timestamp_ms' },
    { key: 'roll_deg', label: 'roll', decimals: 2 },
    { key: 'pitch_deg', label: 'pitch', decimals: 2 },
    { key: 'yaw_deg', label: 'yaw', decimals: 2 },
    { key: 'acc_x', label: 'acc_x', decimals: 3 },
    { key: 'acc_y', label: 'acc_y', decimals: 3 },
    { key: 'acc_z', label: 'acc_z', decimals: 3 },
    { key: 'lat', label: 'lat', decimals: 7 },
    { key: 'lon', label: 'lon', decimals: 7 },
    { key: 'gps_speed_kmh', label: 'gps_spd', decimals: 2 },
    { key: 'altitude_m', label: 'alt', decimals: 2 },
    { key: 'sats', label: 'sats' },
    { key: 'gps_valid', label: 'valid' },
    { key: 'gps_new', label: 'new' },
    { key: 'rpm', label: 'rpm' },
    { key: 'can_speed_kmh', label: 'can_spd', decimals: 2 },
    { key: 'gear', label: 'gear' },
    { key: 'throttle_pct', label: 'thr', decimals: 2 },
    { key: 'engine_load_pct', label: 'load', decimals: 2 },
    { key: 'coolant_temp_c', label: 'cool', decimals: 1 },
    { key: 'iat_temp_c', label: 'iat', decimals: 1 },
    { key: 'baro_kpa', label: 'baro' },
    { key: 'ecu_voltage_v', label: 'volt', decimals: 3 }
  ]);

export const RawDataTable = {
    name: 'RawDataTable',
    props: {
      rows: {
        type: Array,
        required: true
      },
      totalCount: {
        type: Number,
        required: true
      },
      windowStart: {
        type: Number,
        required: true
      },
      windowEnd: {
        type: Number,
        required: true
      },
      activeIndex: {
        type: Number,
        required: true
      }
    },
    emits: ['select-index', 'jump'],
    setup() {
      function formatCell(row, col) {
        const val = row[col.key];
        return col.decimals !== undefined ? formatNum(val, col.decimals) : val;
      }

      return {
        columns: TABLE_COLUMNS,
        formatCell
      };
    },
    template: `
      <div class="bg-bg border border-border rounded-md overflow-hidden">
        <div class="px-3 py-1.5 border-b border-border flex flex-wrap items-center justify-between gap-2">
          <div class="flex items-center gap-2">
            <span class="text-[12px] font-medium">Tabella CSV (finestra attorno al cursore)</span>
            <span class="text-[11px] text-text-muted mono-num">
              righe {{ windowStart + 1 }}–{{ windowEnd }} di {{ totalCount }}
            </span>
          </div>
          <div class="flex items-center gap-1.5">
            <button
              type="button"
              class="px-2 py-0.5 rounded border border-border text-[11px] text-text-secondary hover:bg-surface-hover disabled:opacity-40"
              :disabled="activeIndex <= 0"
              @click="$emit('jump', -50)"
            >-50</button>
            <button
              type="button"
              class="px-2 py-0.5 rounded border border-border text-[11px] text-text-secondary hover:bg-surface-hover disabled:opacity-40"
              :disabled="activeIndex >= totalCount - 1"
              @click="$emit('jump', 50)"
            >+50</button>
          </div>
        </div>

        <div class="overflow-x-auto max-h-[300px] overflow-y-auto">
          <table class="telemetry-table mono-num">
            <thead>
              <tr>
                <th>#</th>
                <th v-for="col in columns" :key="col.key">{{ col.label }}</th>
              </tr>
            </thead>
            <tbody>
              <tr
                v-for="row in rows"
                :key="row._idx"
                :class="{ 'is-active': row._idx === activeIndex }"
                class="cursor-pointer"
                @click="$emit('select-index', row._idx)"
              >
                <td class="text-text-muted">{{ row._idx + 1 }}</td>
                <td v-for="col in columns" :key="col.key">{{ formatCell(row, col) }}</td>
              </tr>
            </tbody>
          </table>
        </div>
      </div>
    `
  };
