import { GRAVITY_MS2, IMU_MAPPING } from '../core/config.js';
import { signed as formatSigned } from '../core/formatters.js';
import * as imu from '../core/imu.js';
import { SegmentedControl } from './SegmentedControl.js';

const { ref, computed, onMounted, onBeforeUnmount } = Vue;

const COLORS = Object.freeze({
    lonPos: '#e0a458',   // amber -> throttle (+long)
    lonNeg: '#c97b84',   // rose -> brake (-long)
    latPos: '#5b9bd5',   // blue -> right (+lat, matches Roll right)
    latNeg: '#4db6ac',   // teal -> left (-lat, matches Roll left)
    vert: '#8fa89b',     // muted sage -> vertical (Z)
    neutral: '#a1a8b3'
  });

  function halfBarPct(value, maxVal) {
    if (!maxVal || !Number.isFinite(value)) return 0;
    return Math.min(50, (Math.abs(value) / maxVal) * 50);
  }

export const AccelCard = {
    name: 'AccelCard',
    components: {
      SegmentedControl
    },
    props: {
      chartId: {
        type: String,
        required: true
      },
      title: {
        type: String,
        required: true
      },
      activeRow: {
        type: Object,
        required: true
      },
      activeIndex: {
        type: Number,
        required: true
      },
      unit: {
        type: String,
        default: 'g' // g | ms2
      },
      smoothWindow: {
        type: Number,
        default: 1 // 1 | 3 | 5
      },
      showVertical: {
        type: Boolean,
        default: false
      },
      sessionVersion: {
        type: Number,
        default: 0
      },
      getSession: {
        type: Function,
        required: true
      }
    },
    emits: ['mount-chart', 'unmount-chart', 'update:unit', 'update:smoothWindow', 'update:showVertical'],
    setup(props, { emit }) {
      const chartEl = ref(null);
      const deadzone = IMU_MAPPING.accelDeadzoneMs2;

      const unitOptions = [
        { value: 'ms2', label: 'm/s²' },
        { value: 'g', label: 'g' }
      ];

      const smoothOptions = [
        { value: 1, label: 'Raw' },
        { value: 3, label: '0.3s' },
        { value: 5, label: '0.5s' }
      ];

      const unitLabel = computed(() => (props.unit === 'g' ? 'g' : 'm/s²'));
      const scaleFactor = computed(() => (props.unit === 'g' ? 1 / GRAVITY_MS2 : 1));

      const accelData = computed(() => {
        void props.sessionVersion;
        const session = props.getSession();
        return imu.buildAccelSeries(session, props.smoothWindow);
      });

      const currentSample = computed(() => {
        const d = accelData.value;
        const idx = props.activeIndex;
        if (!d.lon || d.lon.length === 0 || idx < 0 || idx >= d.lon.length) {
          return { lon: 0, lat: 0, vert: 0, comb: 0 };
        }
        return {
          lon: d.lon[idx],
          lat: d.lat[idx],
          vert: d.vert[idx],
          comb: d.comb[idx]
        };
      });

      const lonColor = computed(() => {
        const v = currentSample.value.lon;
        if (Math.abs(v) < deadzone) return COLORS.neutral;
        return v > 0 ? COLORS.lonPos : COLORS.lonNeg;
      });

      const latColor = computed(() => {
        const v = currentSample.value.lat;
        if (Math.abs(v) < deadzone) return COLORS.neutral;
        return v > 0 ? COLORS.latPos : COLORS.latNeg;
      });

      const lonText = computed(() => imu.formatLonAccel(currentSample.value.lon, props.unit));
      const latText = computed(() => imu.formatLatAccel(currentSample.value.lat, props.unit));
      const combText = computed(() => imu.formatAccelValue(currentSample.value.comb, props.unit));
      const vertText = computed(() => {
        const v = currentSample.value.vert * scaleFactor.value;
        return `${formatSigned(v, 2)} ${unitLabel.value}`;
      });

      // Match the time-series symmetric bound so bars and chart read on the exact same scale
      const horizBoundDisplay = computed(() => {
        const d = accelData.value;
        const maxMs2 = Math.max(d.maxGas, d.maxBrake, d.maxLeft, d.maxRight, 0.25);
        return imu.accelBound(maxMs2 * scaleFactor.value, props.unit);
      });

      const vertBoundDisplay = computed(() => {
        const d = accelData.value;
        const maxMs2 = Math.max(d.maxVertAbs, 0.25);
        return imu.accelBound(maxMs2 * scaleFactor.value, props.unit);
      });

      const horizBoundMs2 = computed(() => horizBoundDisplay.value / scaleFactor.value);
      const vertBoundMs2 = computed(() => vertBoundDisplay.value / scaleFactor.value);

      function formatCompactPeak(ms2) {
        const val = ms2 * scaleFactor.value;
        return props.unit === 'g' ? `${val.toFixed(2)}g` : val.toFixed(2);
      }

      function buildBarRow(opts) {
        const value = opts.value;
        const bound = opts.boundMs2;
        const pct = halfBarPct(value, bound);
        const isPos = value >= 0;
        const fillStyle = value === 0 || pct < 0.2
          ? null
          : isPos
            ? { left: '50%', width: `${pct.toFixed(2)}%`, backgroundColor: opts.posColor }
            : { right: '50%', width: `${pct.toFixed(2)}%`, backgroundColor: opts.negColor };

        const negTickPct = halfBarPct(opts.maxNegMs2, bound);
        const posTickPct = halfBarPct(opts.maxPosMs2, bound);
        const closeToCenter = negTickPct < 14 && posTickPct < 14;

        // Keep peak numbers centered above their ticks, avoiding collisions near 0 or track edges
        const negLabelStyle = negTickPct > 0.3
          ? {
              left: `${(50 - negTickPct).toFixed(2)}%`,
              color: opts.negColor,
              transform: closeToCenter
                ? 'translateX(-100%)'
                : negTickPct > 42
                  ? 'translateX(0%)'
                  : 'translateX(-50%)',
              paddingRight: closeToCenter ? '3px' : '0'
            }
          : null;

        const posLabelStyle = posTickPct > 0.3
          ? {
              left: `${(50 + posTickPct).toFixed(2)}%`,
              color: opts.posColor,
              transform: closeToCenter
                ? 'translateX(0%)'
                : posTickPct > 42
                  ? 'translateX(-100%)'
                  : 'translateX(-50%)',
              paddingLeft: closeToCenter ? '3px' : '0'
            }
          : null;

        return {
          key: opts.key,
          title: opts.title,
          negLabel: opts.negLabel,
          posLabel: opts.posLabel,
          negColor: opts.negColor,
          posColor: opts.posColor,
          negMaxText: formatCompactPeak(opts.maxNegMs2),
          posMaxText: formatCompactPeak(opts.maxPosMs2),
          negMaxFull: imu.formatAccelValue(opts.maxNegMs2, props.unit),
          posMaxFull: imu.formatAccelValue(opts.maxPosMs2, props.unit),
          valueText: opts.valueText,
          valueColor: opts.valueColor,
          fillStyle,
          negTickLeft: negTickPct > 0.3 ? `${(50 - negTickPct).toFixed(2)}%` : null,
          posTickLeft: posTickPct > 0.3 ? `${(50 + posTickPct).toFixed(2)}%` : null,
          negLabelStyle,
          posLabelStyle
        };
      }

      const barRows = computed(() => {
        const d = accelData.value;
        const cur = currentSample.value;
        const rows = [
          buildBarRow({
            key: 'lon',
            title: 'Long',
            negLabel: 'Freno',
            posLabel: 'Gas',
            negColor: COLORS.lonNeg,
            posColor: COLORS.lonPos,
            value: cur.lon,
            boundMs2: horizBoundMs2.value,
            maxNegMs2: d.maxBrake,
            maxPosMs2: d.maxGas,
            valueText: lonText.value,
            valueColor: lonColor.value
          }),
          buildBarRow({
            key: 'lat',
            title: 'Lat',
            negLabel: 'SX',
            posLabel: 'DX',
            negColor: COLORS.latNeg,
            posColor: COLORS.latPos,
            value: cur.lat,
            boundMs2: horizBoundMs2.value,
            maxNegMs2: d.maxLeft,
            maxPosMs2: d.maxRight,
            valueText: latText.value,
            valueColor: latColor.value
          })
        ];

        if (props.showVertical) {
          let maxVertNeg = 0;
          let maxVertPos = 0;
          for (let i = 0; i < d.vert.length; i += 1) {
            if (d.vert[i] > maxVertPos) maxVertPos = d.vert[i];
            if (-d.vert[i] > maxVertNeg) maxVertNeg = -d.vert[i];
          }
          rows.push(
            buildBarRow({
              key: 'vert',
              title: 'Vert',
              negLabel: '−',
              posLabel: '+',
              negColor: COLORS.vert,
              posColor: COLORS.vert,
              value: cur.vert,
              boundMs2: vertBoundMs2.value,
              maxNegMs2: maxVertNeg,
              maxPosMs2: maxVertPos,
              valueText: vertText.value,
              valueColor: Math.abs(cur.vert) < deadzone ? COLORS.neutral : COLORS.vert
            })
          );
        }

        return rows;
      });

      function formatBound(bound) {
        const dec = props.unit === 'g' ? (bound < 0.5 ? 2 : 1) : (bound <= 3 ? 1 : 0);
        return `±${bound.toFixed(dec)}`;
      }

      const scaleLabelText = computed(() => {
        const horiz = formatBound(horizBoundDisplay.value);
        if (!props.showVertical) {
          return `${horiz} ${unitLabel.value}`;
        }
        const vert = formatBound(vertBoundDisplay.value);
        return `H ${horiz} · Z ${vert} ${unitLabel.value}`;
      });

      const maxCombText = computed(() => imu.formatAccelValue(accelData.value.maxComb, props.unit));

      onMounted(() => {
        emit('mount-chart', { id: props.chartId, el: chartEl.value });
      });

      onBeforeUnmount(() => {
        emit('unmount-chart', props.chartId);
      });

      return {
        COLORS,
        chartEl,
        unitOptions,
        smoothOptions,
        unitLabel,
        lonColor,
        latColor,
        lonText,
        latText,
        combText,
        vertText,
        barRows,
        scaleLabelText,
        maxCombText
      };
    },
    template: `
      <div class="isolate bg-surface border border-border rounded-md overflow-hidden flex flex-col">
        <!-- Header -->
        <div class="px-3 py-2 border-b border-border flex flex-wrap items-center justify-between gap-2">
          <div class="flex items-center gap-2 min-w-0">
            <h3 class="text-[12px] font-medium truncate">{{ title }}</h3>
            <span class="text-[11px] text-text-muted">{{ unitLabel }} (senza gravità)</span>
          </div>

          <div class="mono-num text-[11px] flex flex-wrap items-center gap-2.5 shrink-0">
            <span :style="{ color: lonColor }">Long {{ lonText }}</span>
            <span :style="{ color: latColor }">Lat {{ latText }}</span>
            <span class="text-text-secondary">Tot {{ combText }}</span>
            <span v-if="showVertical" :style="{ color: COLORS.vert }">Vert {{ vertText }}</span>
          </div>
        </div>

        <!-- Compact toolbar -->
        <div class="px-3 py-1.5 border-b border-border bg-bg/40 flex flex-wrap items-center justify-between gap-2">
          <div class="flex flex-wrap items-center gap-2">
            <segmented-control
              :options="unitOptions"
              :model-value="unit"
              aria-label="Unità accelerazioni lineari"
              @update:model-value="$emit('update:unit', $event)"
            />

            <div class="flex items-center gap-1.5">
              <span class="text-[10px] text-text-muted">Filtro:</span>
              <segmented-control
                :options="smoothOptions"
                :model-value="smoothWindow"
                aria-label="Filtro media mobile accelerazioni"
                mono
                @update:model-value="$emit('update:smoothWindow', $event)"
              />
            </div>
          </div>

          <button
            type="button"
            class="px-2 py-1 rounded border text-[11px] transition-colors"
            :class="showVertical
              ? 'border-[#8fa89b]/60 bg-surface-hover text-[#8fa89b]'
              : 'border-border text-text-muted hover:text-text hover:bg-surface-hover'"
            title="Mostra o nascondi asse verticale (Z)"
            :aria-pressed="showVertical"
            @click="$emit('update:showVertical', !showVertical)"
          >Vert (Z)</button>
        </div>

        <!-- Full-width bidirectional level bars -->
        <div class="px-3 py-3 border-b border-border bg-bg/40 flex flex-col">
          <div class="divide-y divide-border/50">
            <div
              v-for="row in barRows"
              :key="row.key"
              class="space-y-1 py-3.5 first:pt-0.5 last:pb-3"
            >
              <!-- Axis title + current value side by side -->
              <div class="flex items-baseline gap-2.5 text-[10.5px]">
                <span class="text-text-secondary font-medium uppercase tracking-wider">{{ row.title }}</span>
                <span class="mono-num font-medium" :style="{ color: row.valueColor }">{{ row.valueText }}</span>
              </div>

              <div class="flex items-end gap-2">
                <span class="w-10 text-right text-[10px] font-medium leading-[12px] pb-[1px] shrink-0" :style="{ color: row.negColor }">{{ row.negLabel }}</span>

                <div class="flex-1 min-w-0">
                  <!-- Peak values positioned directly above their tick marks -->
                  <div class="relative h-3.5 w-full mono-num text-[9.5px] leading-none">
                    <span
                      v-if="row.negLabelStyle"
                      class="absolute bottom-0.5 whitespace-nowrap opacity-90"
                      :style="row.negLabelStyle"
                    >{{ row.negMaxText }}</span>
                    <span
                      v-if="row.posLabelStyle"
                      class="absolute bottom-0.5 whitespace-nowrap opacity-90"
                      :style="row.posLabelStyle"
                    >{{ row.posMaxText }}</span>
                  </div>

                  <!-- Bar track -->
                  <div class="relative h-2.5 rounded-sm bg-surface-alt border border-border/80 overflow-hidden">
                    <!-- Center zero reference -->
                    <div class="absolute inset-y-0 left-1/2 w-px bg-border-strong -translate-x-1/2 z-10"></div>

                    <!-- Session peak markers -->
                    <div
                      v-if="row.negTickLeft"
                      class="absolute inset-y-0 w-[2px] -translate-x-1/2 opacity-80 z-10"
                      :style="{ left: row.negTickLeft, backgroundColor: row.negColor }"
                      :title="row.negLabel + ' max: ' + row.negMaxFull"
                    ></div>
                    <div
                      v-if="row.posTickLeft"
                      class="absolute inset-y-0 w-[2px] -translate-x-1/2 opacity-80 z-10"
                      :style="{ left: row.posTickLeft, backgroundColor: row.posColor }"
                      :title="row.posLabel + ' max: ' + row.posMaxFull"
                    ></div>

                    <!-- Active bidirectional fill anchored at zero -->
                    <div
                      v-if="row.fillStyle"
                      class="absolute inset-y-0 opacity-85"
                      :style="row.fillStyle"
                    ></div>
                  </div>
                </div>

                <span class="w-10 text-left text-[10px] font-medium leading-[12px] pb-[1px] shrink-0" :style="{ color: row.posColor }">{{ row.posLabel }}</span>
              </div>
            </div>
          </div>

          <div class="pt-2 border-t border-border/50 flex items-baseline justify-between gap-2 mono-num text-[9.5px] text-text-muted">
            <span>Scala {{ scaleLabelText }}</span>
            <span>Tot max <strong class="text-text-secondary font-medium">{{ maxCombText }}</strong></span>
          </div>
        </div>

        <!-- Stacked ECharts time series (Long / Lat, plus optional Vert Z band) -->
        <div class="p-2 flex-1">
          <div ref="chartEl" :class="showVertical ? 'chart-box-accel-3' : 'chart-box-accel'"></div>
        </div>
      </div>
    `
  };