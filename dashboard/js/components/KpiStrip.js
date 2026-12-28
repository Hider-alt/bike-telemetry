import * as fmt from '../core/formatters.js';
import { formatRoll, mapRollDeg } from '../core/imu.js';

const { computed } = Vue;

export const KpiStrip = {
  name: 'KpiStrip',
    props: {
      stats: {
        type: Object,
        required: true
      },
      activeRow: {
        type: Object,
        required: true
      }
    },
    setup(props) {
      const items = computed(() => {
        const s = props.stats;
        const r = props.activeRow;
        const hasCan = s.hasCanData;

        return [
          {
            label: 'Durata',
            value: fmt.elapsed(s.durationMs)
          },
          {
            label: 'Distanza GPS',
            value: fmt.distance(s.distanceM)
          },
          {
            label: 'Velocità',
            value: `${hasCan ? fmt.num(r.can_speed_kmh, 1) : fmt.num(r.gps_speed_kmh, 1)} km/h`
          },
          {
            label: 'RPM',
            value: hasCan ? String(r.rpm) : null
          },
          {
            label: 'Gas',
            value: hasCan ? `${fmt.num(r.throttle_pct, 1)}%` : null
          },
          {
            label: 'Piega (Roll)',
            value: formatRoll(mapRollDeg(r), 1)
          },
          {
            label: 'Liquido raffr.',
            value: hasCan ? `${fmt.num(r.coolant_temp_c, 0)}°C` : null
          },
          {
            label: 'Altitudine',
            value: `${fmt.num(r.altitude_m, 1)} m`
          }
        ];
      });

      return { items };
    },
    template: `
      <div class="px-3 py-1.5 grid grid-cols-2 sm:grid-cols-4 2xl:grid-cols-8 gap-x-5 gap-y-1.5 text-[11px]">
        <div
          v-for="item in items"
          :key="item.label"
          class="flex items-baseline justify-start gap-1.5 whitespace-nowrap min-w-0"
        >
          <span class="text-text-muted">{{ item.label }}</span>
          <span v-if="item.value === null" class="mono-num text-text-muted">—</span>
          <span v-else class="mono-num text-text font-medium">{{ item.value }}</span>
        </div>
      </div>
    `
  };
