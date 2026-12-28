import { IMU_MAPPING } from '../core/config.js';
import { num as formatNum, signed as formatSigned } from '../core/formatters.js';
import * as imu from '../core/imu.js';
import { SegmentedControl } from './SegmentedControl.js';

const { ref, computed, onMounted, onBeforeUnmount } = Vue;

const DEG_TO_RAD = Math.PI / 180;

// Rear-view protractor geometry (pivot at tire contact patch)
const REAR_CX = 105;
const REAR_CY = 110;
const REAR_R = 72;
const REAR_CLAMP = 65;

// Side-view protractor geometry (pivot mid-wheelbase, bike facing right)
const SIDE_CX = 104;
const SIDE_CY = 76;
const SIDE_R = 62;
const SIDE_CLAMP = 40;

const COLORS = Object.freeze({
  left: '#4db6ac',   // teal -> left
  right: '#5b9bd5',  // blue -> right
  down: '#c97b84',   // rose -> nose down (braking)
  up: '#e0a458',     // amber -> nose up (acceleration)
  neutral: '#a1a8b3'
});

function clamp(val, min, max) {
  return Math.max(min, Math.min(max, val));
}

function rearPoint(deg, radius) {
  const rad = deg * DEG_TO_RAD;
  return {
    x: REAR_CX + radius * Math.sin(rad),
    y: REAR_CY - radius * Math.cos(rad)
  };
}

function sidePoint(deg, radius) {
  const rad = deg * DEG_TO_RAD;
  return {
    x: SIDE_CX + radius * Math.cos(rad),
    y: SIDE_CY - radius * Math.sin(rad)
  };
}

function buildRearTicks() {
  const ticks = [];
  for (let d = -60; d <= 60; d += 15) {
    const major = d === 0 || Math.abs(d) === 30 || Math.abs(d) === 45 || Math.abs(d) === 60;
    const p1 = rearPoint(d, REAR_R - (major ? 6 : 3));
    const p2 = rearPoint(d, REAR_R);
    const lbl = rearPoint(d, REAR_R + 11);
    ticks.push({
      deg: d,
      x1: p1.x.toFixed(1),
      y1: p1.y.toFixed(1),
      x2: p2.x.toFixed(1),
      y2: p2.y.toFixed(1),
      lx: lbl.x.toFixed(1),
      ly: (lbl.y + 3).toFixed(1),
      label: d === 0 || Math.abs(d) === 45 ? `${Math.abs(d)}°` : '',
      major
    });
  }
  return ticks;
}

function buildSideTicks() {
  const ticks = [];
  for (let d = -30; d <= 30; d += 15) {
    const major = d === 0 || Math.abs(d) === 30;
    const p1 = sidePoint(d, SIDE_R - (major ? 6 : 3));
    const p2 = sidePoint(d, SIDE_R);
    const lbl = sidePoint(d, SIDE_R + 13);
    ticks.push({
      deg: d,
      x1: p1.x.toFixed(1),
      y1: p1.y.toFixed(1),
      x2: p2.x.toFixed(1),
      y2: p2.y.toFixed(1),
      lx: lbl.x.toFixed(1),
      ly: (lbl.y + 3).toFixed(1),
      label: d === 0 ? '0°' : Math.abs(d) === 30 ? `${d > 0 ? '+' : '−'}30°` : '',
      major
    });
  }
  return ticks;
}

function rearArcPath() {
  const start = rearPoint(-60, REAR_R);
  const end = rearPoint(60, REAR_R);
  return `M ${start.x.toFixed(1)} ${start.y.toFixed(1)} A ${REAR_R} ${REAR_R} 0 0 1 ${end.x.toFixed(1)} ${end.y.toFixed(1)}`;
}

function sideArcPath() {
  const start = sidePoint(35, SIDE_R);
  const end = sidePoint(-35, SIDE_R);
  return `M ${start.x.toFixed(1)} ${start.y.toFixed(1)} A ${SIDE_R} ${SIDE_R} 0 0 1 ${end.x.toFixed(1)} ${end.y.toFixed(1)}`;
}

const REAR_TICKS = buildRearTicks();
const SIDE_TICKS = buildSideTicks();
const REAR_ARC_D = rearArcPath();
const SIDE_ARC_D = sideArcPath();

export const ImuAttitudeCard = {
    name: 'ImuAttitudeCard',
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
      unit: {
        type: String,
        default: '°'
      },
      activeRow: {
        type: Object,
        required: true
      },
      offsetMode: {
        type: String,
        default: 'raw' // raw | initial | mean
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
    emits: ['mount-chart', 'unmount-chart', 'update:offsetMode'],
    setup(props, { emit }) {
      const chartEl = ref(null);
      const deadzone = IMU_MAPPING.angleDeadzoneDeg;

      const offsetOptions = [
        { value: 'raw', label: 'Grezzo' },
        { value: 'initial', label: 'Inizio' },
        { value: 'mean', label: 'Media' }
      ];

      const rawOffsets = computed(() => {
        // Track sessionVersion without putting Vue proxies on large CSV row arrays
        void props.sessionVersion;
        const session = props.getSession();
        return imu.computeRawOffsets(session ? session.rows : null, props.offsetMode);
      });

      const peaks = computed(() => {
        void props.sessionVersion;
        const session = props.getSession();
        return imu.computeAttitudePeaks(session ? session.rows : null, rawOffsets.value);
      });

      const rollDeg = computed(() => {
        if (props.offsetMode !== 'raw' && imu.isUninitializedRow(props.activeRow)) return 0;
        return imu.mapRollDeg(props.activeRow, rawOffsets.value.roll);
      });
      const pitchDeg = computed(() => {
        if (props.offsetMode !== 'raw' && imu.isUninitializedRow(props.activeRow)) return 0;
        return imu.mapPitchDeg(props.activeRow, rawOffsets.value.pitch);
      });

      const clampedRoll = computed(() => clamp(rollDeg.value, -REAR_CLAMP, REAR_CLAMP));
      const clampedPitch = computed(() => clamp(pitchDeg.value, -SIDE_CLAMP, SIDE_CLAMP));

      const rollColor = computed(() => {
        if (Math.abs(rollDeg.value) < deadzone) return COLORS.neutral;
        return rollDeg.value > 0 ? COLORS.right : COLORS.left;
      });

      const pitchColor = computed(() => {
        if (Math.abs(pitchDeg.value) < deadzone) return COLORS.neutral;
        return pitchDeg.value > 0 ? COLORS.up : COLORS.down;
      });

      const rollText = computed(() => imu.formatRoll(rollDeg.value, 1));
      const pitchText = computed(() => imu.formatPitch(pitchDeg.value, 1));

      const rearTransform = computed(() => `rotate(${clampedRoll.value.toFixed(2)}, ${REAR_CX}, ${REAR_CY})`);
      const sideTransform = computed(() => `rotate(${(-clampedPitch.value).toFixed(2)}, ${SIDE_CX}, ${SIDE_CY})`);

      const rearWedgePath = computed(() => {
        const a = clampedRoll.value;
        if (Math.abs(a) < 0.3) return '';
        const top = rearPoint(0, REAR_R);
        const end = rearPoint(a, REAR_R);
        const sweep = a > 0 ? 1 : 0;
        return `M ${REAR_CX} ${REAR_CY} L ${top.x.toFixed(1)} ${top.y.toFixed(1)} A ${REAR_R} ${REAR_R} 0 0 ${sweep} ${end.x.toFixed(1)} ${end.y.toFixed(1)} Z`;
      });

      const sideWedgePath = computed(() => {
        const p = clampedPitch.value;
        if (Math.abs(p) < 0.3) return '';
        const level = sidePoint(0, SIDE_R);
        const end = sidePoint(p, SIDE_R);
        // Positive pitch lifts the nose UP (counter-clockwise in SVG)
        const sweep = p > 0 ? 0 : 1;
        return `M ${SIDE_CX} ${SIDE_CY} L ${level.x.toFixed(1)} ${level.y.toFixed(1)} A ${SIDE_R} ${SIDE_R} 0 0 ${sweep} ${end.x.toFixed(1)} ${end.y.toFixed(1)} Z`;
      });

      const rearPeakLeftPt = computed(() => {
        if (peaks.value.maxLeft < deadzone) return null;
        return rearPoint(-clamp(peaks.value.maxLeft, 0, REAR_CLAMP), REAR_R);
      });
      const rearPeakRightPt = computed(() => {
        if (peaks.value.maxRight < deadzone) return null;
        return rearPoint(clamp(peaks.value.maxRight, 0, REAR_CLAMP), REAR_R);
      });

      const sidePeakUpPt = computed(() => {
        if (peaks.value.maxUp < deadzone) return null;
        return sidePoint(clamp(peaks.value.maxUp, 0, SIDE_CLAMP), SIDE_R);
      });
      const sidePeakDownPt = computed(() => {
        if (peaks.value.maxDown < deadzone) return null;
        return sidePoint(-clamp(peaks.value.maxDown, 0, SIDE_CLAMP), SIDE_R);
      });

      const offsetHint = computed(() => {
        if (props.offsetMode === 'raw') return '';
        const r = rawOffsets.value.roll * IMU_MAPPING.rollSign;
        const p = rawOffsets.value.pitch * IMU_MAPPING.pitchSign;
        return `offset ${formatSigned(r, 1)}° / ${formatSigned(p, 1)}°`;
      });

      onMounted(() => {
        emit('mount-chart', { id: props.chartId, el: chartEl.value });
      });

      onBeforeUnmount(() => {
        emit('unmount-chart', props.chartId);
      });

      return {
        COLORS,
        REAR_CX,
        REAR_CY,
        REAR_R,
        REAR_TICKS,
        REAR_ARC_D,
        SIDE_CX,
        SIDE_CY,
        SIDE_R,
        SIDE_TICKS,
        SIDE_ARC_D,
        chartEl,
        offsetOptions,
        offsetHint,
        peaks,
        rollColor,
        pitchColor,
        rollText,
        pitchText,
        rearTransform,
        sideTransform,
        rearWedgePath,
        sideWedgePath,
        rearPeakLeftPt,
        rearPeakRightPt,
        sidePeakUpPt,
        sidePeakDownPt,
        formatNum
      };
    },
    template: `
      <div class="isolate bg-surface border border-border rounded-md overflow-hidden flex flex-col">
        <!-- Header -->
        <div class="px-3 py-2 border-b border-border flex flex-wrap items-center justify-between gap-2">
          <div class="flex items-center gap-2 min-w-0">
            <h3 class="text-[12px] font-medium truncate">{{ title }}</h3>
            <span v-if="unit" class="text-[11px] text-text-muted">{{ unit }}</span>
          </div>

          <div class="flex flex-wrap items-center gap-2.5">
            <div class="mono-num text-[11px] flex items-center gap-3 shrink-0">
              <span :style="{ color: rollColor }">Roll {{ rollText }}</span>
              <span :style="{ color: pitchColor }">Pitch {{ pitchText }}</span>
            </div>

            <div class="flex items-center gap-1.5">
              <span class="text-[10px] text-text-muted">Zero:</span>
              <segmented-control
                :options="offsetOptions"
                :model-value="offsetMode"
                aria-label="Riferimento zero orientamento IMU"
                @update:model-value="$emit('update:offsetMode', $event)"
              />
            </div>
          </div>
        </div>

        <!-- Instant 2D attitude gauges (Rear Roll + Side Pitch) -->
        <div class="px-3 pt-2.5 pb-2 border-b border-border grid grid-cols-1 sm:grid-cols-2 gap-2.5 bg-bg/40">
          <!-- Rear View: Roll (left / right) -->
          <div class="bg-surface-alt/55 border border-border/80 rounded px-2 pt-1.5 pb-2 flex flex-col items-center">
            <div class="w-full flex items-baseline justify-between gap-2 text-[10px] px-0.5 mb-0.5">
              <span class="text-text-secondary font-medium uppercase tracking-wider">Posteriore</span>
              <span class="text-text-muted">Piega (Roll)</span>
            </div>

            <svg viewBox="0 0 210 132" class="w-full max-w-[235px] h-[132px]" role="img" :aria-label="'Piega (Roll) ' + rollText">
              <!-- Ground line & directional hints -->
              <line x1="16" :y1="REAR_CY" x2="194" :y2="REAR_CY" stroke="#2d333d" stroke-width="1" />
              <text x="16" :y="REAR_CY - 6" font-size="10" font-weight="600" :fill="COLORS.left">SX</text>
              <text x="194" :y="REAR_CY - 6" font-size="10" font-weight="600" text-anchor="end" :fill="COLORS.right">DX</text>

              <!-- Protractor arc -->
              <path :d="REAR_ARC_D" fill="none" stroke="#2d333d" stroke-width="1.2" />
              <g v-for="t in REAR_TICKS" :key="'r' + t.deg">
                <line
                  :x1="t.x1" :y1="t.y1" :x2="t.x2" :y2="t.y2"
                  :stroke="t.deg === 0 ? '#5b6472' : '#39404b'"
                  :stroke-width="t.major ? 1.3 : 1"
                />
                <text
                  v-if="t.label"
                  :x="t.lx" :y="t.ly"
                  font-size="8.5"
                  text-anchor="middle"
                  fill="#6f7682"
                  class="mono-num"
                >{{ t.label }}</text>
              </g>

              <!-- Active lean wedge -->
              <path v-if="rearWedgePath" :d="rearWedgePath" :fill="rollColor" fill-opacity="0.16" />

              <!-- Session peak markers on the arc -->
              <circle v-if="rearPeakLeftPt" :cx="rearPeakLeftPt.x" :cy="rearPeakLeftPt.y" r="3" :fill="COLORS.left" fill-opacity="0.85" />
              <circle v-if="rearPeakRightPt" :cx="rearPeakRightPt.x" :cy="rearPeakRightPt.y" r="3" :fill="COLORS.right" fill-opacity="0.85" />

              <!-- Rotating rear-view motorcycle silhouette -->
              <g :transform="rearTransform">
                <line :x1="REAR_CX" :y1="REAR_CY" :x2="REAR_CX" :y2="REAR_CY - REAR_R" :stroke="rollColor" stroke-width="1.1" stroke-dasharray="3 3" opacity="0.8" />
                <!-- Tire -->
                <rect :x="REAR_CX - 8.5" :y="REAR_CY - 30" width="17" height="30" rx="6.5" fill="#1b1e23" stroke="#d5dae2" stroke-width="1.5" />
                <line :x1="REAR_CX" :y1="REAR_CY - 27" :x2="REAR_CX" :y2="REAR_CY - 3" stroke="#39404b" stroke-width="1" />
                <!-- Tail & seat cowl -->
                <path
                  :d="'M ' + (REAR_CX - 11) + ' ' + (REAR_CY - 29) + ' L ' + (REAR_CX - 14) + ' ' + (REAR_CY - 43) + ' L ' + (REAR_CX + 14) + ' ' + (REAR_CY - 43) + ' L ' + (REAR_CX + 11) + ' ' + (REAR_CY - 29) + ' Z'"
                  fill="#22262c" stroke="#c8ced8" stroke-width="1.3" stroke-linejoin="round"
                />
                <!-- Tail light -->
                <line :x1="REAR_CX - 7" :y1="REAR_CY - 36" :x2="REAR_CX + 7" :y2="REAR_CY - 36" stroke="#c97b84" stroke-width="2" stroke-linecap="round" opacity="0.8" />
                <!-- Handlebars + mirrors -->
                <path
                  :d="'M ' + (REAR_CX - 25) + ' ' + (REAR_CY - 48) + ' Q ' + REAR_CX + ' ' + (REAR_CY - 55) + ' ' + (REAR_CX + 25) + ' ' + (REAR_CY - 48)"
                  fill="none" stroke="#c8ced8" stroke-width="1.8" stroke-linecap="round"
                />
                <circle :cx="REAR_CX - 26" :cy="REAR_CY - 54" r="2.5" fill="none" stroke="#767e8b" stroke-width="1.1" />
                <line :x1="REAR_CX - 21" :y1="REAR_CY - 49" :x2="REAR_CX - 24" :y2="REAR_CY - 52" stroke="#767e8b" stroke-width="1" />
                <circle :cx="REAR_CX + 26" :cy="REAR_CY - 54" r="2.5" fill="none" stroke="#767e8b" stroke-width="1.1" />
                <line :x1="REAR_CX + 21" :y1="REAR_CY - 49" :x2="REAR_CX + 24" :y2="REAR_CY - 52" stroke="#767e8b" stroke-width="1" />
                <!-- Subtle rider torso & helmet outline -->
                <path
                  :d="'M ' + (REAR_CX - 12) + ' ' + (REAR_CY - 44) + ' C ' + (REAR_CX - 12) + ' ' + (REAR_CY - 57) + ', ' + (REAR_CX + 12) + ' ' + (REAR_CY - 57) + ', ' + (REAR_CX + 12) + ' ' + (REAR_CY - 44)"
                  fill="#15171a" fill-opacity="0.7" stroke="#8b93a0" stroke-width="1.2"
                />
                <circle :cx="REAR_CX" :cy="REAR_CY - 61" r="6.5" fill="#1b1e23" stroke="#d5dae2" stroke-width="1.3" />
                <!-- Pointer tip on protractor arc -->
                <circle :cx="REAR_CX" :cy="REAR_CY - REAR_R" r="3.4" :fill="rollColor" stroke="#0f1012" stroke-width="1.2" />
              </g>

              <!-- Contact patch pivot dot -->
              <circle :cx="REAR_CX" :cy="REAR_CY" r="2.5" fill="#e8eaed" />
            </svg>

            <div class="w-full flex items-baseline justify-between gap-2 px-1 mono-num text-[10px]">
              <span class="text-text-muted">max <span :style="{ color: COLORS.left }">{{ formatNum(peaks.maxLeft, 1) }}°</span></span>
              <span class="text-[12px] font-medium" :style="{ color: rollColor }">{{ rollText }}</span>
              <span class="text-text-muted"><span :style="{ color: COLORS.right }">{{ formatNum(peaks.maxRight, 1) }}°</span> max</span>
            </div>
          </div>

          <!-- Side View: Pitch -->
          <div class="bg-surface-alt/55 border border-border/80 rounded px-2 pt-1.5 pb-2 flex flex-col items-center">
            <div class="w-full flex items-baseline justify-between gap-2 text-[10px] px-0.5 mb-0.5">
              <span class="text-text-secondary font-medium uppercase tracking-wider">Laterale</span>
              <span v-if="offsetHint" class="mono-num text-[#e0a458]">{{ offsetHint }}</span>
              <span v-else class="text-text-muted">Beccheggio (Pitch)</span>
            </div>

            <svg viewBox="0 0 238 132" class="w-full max-w-[258px] h-[132px]" role="img" :aria-label="'Beccheggio (Pitch) ' + pitchText">
              <!-- Ground & horizontal reference -->
              <line x1="18" :y1="SIDE_CY + 16" x2="170" :y2="SIDE_CY + 16" stroke="#2d333d" stroke-width="1" />
              <line x1="36" :y1="SIDE_CY" :x2="SIDE_CX + SIDE_R" :y2="SIDE_CY" stroke="#39404b" stroke-width="1" stroke-dasharray="2 3" />

              <!-- Direction labels near arc -->
              <text x="184" y="24" font-size="9.5" font-weight="600" :fill="COLORS.up">Muso su</text>
              <text x="184" y="126" font-size="9.5" font-weight="600" :fill="COLORS.down">Muso giù</text>

              <!-- Protractor arc on front side -->
              <path :d="SIDE_ARC_D" fill="none" stroke="#2d333d" stroke-width="1.2" />
              <g v-for="t in SIDE_TICKS" :key="'s' + t.deg">
                <line
                  :x1="t.x1" :y1="t.y1" :x2="t.x2" :y2="t.y2"
                  :stroke="t.deg === 0 ? '#5b6472' : '#39404b'"
                  :stroke-width="t.major ? 1.3 : 1"
                />
                <text
                  v-if="t.label"
                  :x="t.lx" :y="t.ly"
                  font-size="8.5"
                  text-anchor="start"
                  fill="#6f7682"
                  class="mono-num"
                >{{ t.label }}</text>
              </g>

              <!-- Active pitch wedge -->
              <path v-if="sideWedgePath" :d="sideWedgePath" :fill="pitchColor" fill-opacity="0.16" />

              <!-- Session peak markers on the arc -->
              <circle v-if="sidePeakUpPt" :cx="sidePeakUpPt.x" :cy="sidePeakUpPt.y" r="3" :fill="COLORS.up" fill-opacity="0.85" />
              <circle v-if="sidePeakDownPt" :cx="sidePeakDownPt.x" :cy="sidePeakDownPt.y" r="3" :fill="COLORS.down" fill-opacity="0.85" />

              <!-- Rotating side-view motorcycle silhouette (facing right) -->
              <g :transform="sideTransform">
                <line :x1="SIDE_CX" :y1="SIDE_CY" :x2="SIDE_CX + SIDE_R" :y2="SIDE_CY" :stroke="pitchColor" stroke-width="1.1" stroke-dasharray="3 3" opacity="0.85" />
                <!-- Rear & front wheels -->
                <circle :cx="SIDE_CX - 36" :cy="SIDE_CY" r="14.5" fill="#15171a" stroke="#d5dae2" stroke-width="2" />
                <circle :cx="SIDE_CX - 36" :cy="SIDE_CY" r="8.5" fill="none" stroke="#4b5563" stroke-width="1" />
                <circle :cx="SIDE_CX - 36" :cy="SIDE_CY" r="2.2" fill="#a1a8b3" />
                <circle :cx="SIDE_CX + 36" :cy="SIDE_CY" r="14.5" fill="#15171a" stroke="#d5dae2" stroke-width="2" />
                <circle :cx="SIDE_CX + 36" :cy="SIDE_CY" r="8.5" fill="none" stroke="#4b5563" stroke-width="1" />
                <circle :cx="SIDE_CX + 36" :cy="SIDE_CY" r="2.2" fill="#a1a8b3" />
                <!-- Swingarm -->
                <line :x1="SIDE_CX - 36" :y1="SIDE_CY" :x2="SIDE_CX - 10" :y2="SIDE_CY - 4" stroke="#a1a8b3" stroke-width="2" stroke-linecap="round" />
                <!-- Front fork -->
                <line :x1="SIDE_CX + 23" :y1="SIDE_CY - 27" :x2="SIDE_CX + 36" :y2="SIDE_CY" stroke="#a1a8b3" stroke-width="2" stroke-linecap="round" />
                <!-- Main body: tail, seat, tank, fairing nose -->
                <path
                  :d="'M ' + (SIDE_CX - 44) + ' ' + (SIDE_CY - 21) +
                      ' L ' + (SIDE_CX - 19) + ' ' + (SIDE_CY - 17) +
                      ' Q ' + (SIDE_CX - 4) + ' ' + (SIDE_CY - 31) + ' ' + (SIDE_CX + 13) + ' ' + (SIDE_CY - 27) +
                      ' L ' + (SIDE_CX + 30) + ' ' + (SIDE_CY - 24) +
                      ' L ' + (SIDE_CX + 33) + ' ' + (SIDE_CY - 17) +
                      ' L ' + (SIDE_CX + 17) + ' ' + (SIDE_CY - 2) +
                      ' L ' + (SIDE_CX - 10) + ' ' + (SIDE_CY - 2) +
                      ' L ' + (SIDE_CX - 21) + ' ' + (SIDE_CY - 13) + ' Z'"
                  fill="#22262c" stroke="#c8ced8" stroke-width="1.3" stroke-linejoin="round"
                />
                <!-- Windshield & clip-on -->
                <path
                  :d="'M ' + (SIDE_CX + 18) + ' ' + (SIDE_CY - 32) + ' Q ' + (SIDE_CX + 25) + ' ' + (SIDE_CY - 30) + ' ' + (SIDE_CX + 29) + ' ' + (SIDE_CY - 24)"
                  fill="none" stroke="#8b93a0" stroke-width="1.4" stroke-linecap="round"
                />
                <line :x1="SIDE_CX + 16" :y1="SIDE_CY - 28" :x2="SIDE_CX + 23" :y2="SIDE_CY - 26" stroke="#e8eaed" stroke-width="1.8" stroke-linecap="round" />
                <!-- Pointer tip on protractor arc -->
                <circle :cx="SIDE_CX + SIDE_R" :cy="SIDE_CY" r="3.4" :fill="pitchColor" stroke="#0f1012" stroke-width="1.2" />
              </g>

              <!-- Pivot marker -->
              <circle :cx="SIDE_CX" :cy="SIDE_CY" r="2.2" fill="#e8eaed" />
            </svg>

            <div class="w-full flex items-baseline justify-between gap-2 px-1 mono-num text-[10px]">
              <span class="text-text-muted">max <span :style="{ color: COLORS.down }">{{ formatNum(peaks.maxDown, 1) }}°</span></span>
              <span class="text-[12px] font-medium" :style="{ color: pitchColor }">{{ pitchText }}</span>
              <span class="text-text-muted"><span :style="{ color: COLORS.up }">{{ formatNum(peaks.maxUp, 1) }}°</span> max</span>
            </div>
          </div>
        </div>

        <!-- Dual-band Roll & Pitch ECharts time series -->
        <div class="p-2 flex-1">
          <div ref="chartEl" class="chart-box-attitude"></div>
        </div>
      </div>
    `
  };