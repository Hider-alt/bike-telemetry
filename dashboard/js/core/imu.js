import { GRAVITY_MS2, IMU_MAPPING } from './config.js';

export function isUninitializedRow(row) {
    if (!row) return true;
    return (
      row.roll_deg === 0 &&
      row.pitch_deg === 0 &&
      row.yaw_deg === 0 &&
      row.quat_r === 0 &&
      row.quat_i === 0 &&
      row.quat_j === 0 &&
      row.quat_k === 0
    );
  }

export function mapRollDeg(row, offsetDeg) {
    if (!row) return 0;
    const raw = (row[IMU_MAPPING.rollAxis] || 0) - (offsetDeg || 0);
    return raw * IMU_MAPPING.rollSign;
  }

export function mapPitchDeg(row, offsetDeg) {
    if (!row) return 0;
    const raw = (row[IMU_MAPPING.pitchAxis] || 0) - (offsetDeg || 0);
    return raw * IMU_MAPPING.pitchSign;
  }

export function mapAccel(row) {
    if (!row) {
      return { lon: 0, lat: 0, vert: 0, comb: 0 };
    }
    const lon = (row[IMU_MAPPING.lonAxis] || 0) * IMU_MAPPING.lonSign;
    const lat = (row[IMU_MAPPING.latAxis] || 0) * IMU_MAPPING.latSign;
    const vert = (row[IMU_MAPPING.vertAxis] || 0) * IMU_MAPPING.vertSign;
    const comb = Math.hypot(lon, lat);
    return { lon, lat, vert, comb };
  }

export function formatRoll(deg, decimals) {
    const d = decimals === undefined ? 1 : decimals;
    if (!Number.isFinite(deg)) return '—';
    const abs = Math.abs(deg);
    if (abs < IMU_MAPPING.angleDeadzoneDeg) {
      return `${abs.toFixed(d)}° Dritta`;
    }
    const side = deg > 0 ? 'DX' : 'SX';
    return `${abs.toFixed(d)}° ${side}`;
  }

export function formatPitch(deg, decimals) {
    const d = decimals === undefined ? 1 : decimals;
    if (!Number.isFinite(deg)) return '—';
    const abs = Math.abs(deg);
    if (abs < IMU_MAPPING.angleDeadzoneDeg) {
      return `${abs.toFixed(d)}° Piana`;
    }
    const dir = deg > 0 ? 'Su' : 'Giù';
    return `${abs.toFixed(d)}° ${dir}`;
  }

export function formatLonAccel(ms2, unit) {
    if (!Number.isFinite(ms2)) return '—';
    const val = unit === 'g' ? ms2 / GRAVITY_MS2 : ms2;
    const u = unit === 'g' ? 'g' : 'm/s²';
    if (Math.abs(ms2) < IMU_MAPPING.accelDeadzoneMs2) {
      return `0.00 ${u}`;
    }
    const dir = ms2 > 0 ? 'Gas' : 'Freno';
    return `${Math.abs(val).toFixed(2)} ${u} ${dir}`;
  }

export function formatLatAccel(ms2, unit) {
    if (!Number.isFinite(ms2)) return '—';
    const val = unit === 'g' ? ms2 / GRAVITY_MS2 : ms2;
    const u = unit === 'g' ? 'g' : 'm/s²';
    if (Math.abs(ms2) < IMU_MAPPING.accelDeadzoneMs2) {
      return `0.00 ${u}`;
    }
    const side = ms2 > 0 ? 'DX' : 'SX';
    return `${Math.abs(val).toFixed(2)} ${u} ${side}`;
  }

export function formatAccelValue(ms2, unit) {
    if (!Number.isFinite(ms2)) return '—';
    const val = unit === 'g' ? ms2 / GRAVITY_MS2 : ms2;
    const u = unit === 'g' ? 'g' : 'm/s²';
    return `${val.toFixed(2)} ${u}`;
  }

export function computeRawOffsets(rows, mode) {
    if (!rows || rows.length === 0 || mode === 'raw') {
      return { roll: 0, pitch: 0 };
    }

    if (mode === 'initial') {
      for (let i = 0; i < rows.length; i += 1) {
        if (!isUninitializedRow(rows[i])) {
          return {
            roll: rows[i][IMU_MAPPING.rollAxis] || 0,
            pitch: rows[i][IMU_MAPPING.pitchAxis] || 0
          };
        }
      }
      return {
        roll: rows[0][IMU_MAPPING.rollAxis] || 0,
        pitch: rows[0][IMU_MAPPING.pitchAxis] || 0
      };
    }

    // 'mean' mode ignores uninitialized all-zero orientation frames
    let sumR = 0;
    let sumP = 0;
    let count = 0;
    for (let i = 0; i < rows.length; i += 1) {
      if (isUninitializedRow(rows[i])) continue;
      sumR += rows[i][IMU_MAPPING.rollAxis] || 0;
      sumP += rows[i][IMU_MAPPING.pitchAxis] || 0;
      count += 1;
    }
    if (count === 0) return { roll: 0, pitch: 0 };
    return { roll: sumR / count, pitch: sumP / count };
  }

export function computeAttitudePeaks(rows, offsets) {
    let maxLeft = 0;   // magnitude of negative mapped roll
    let maxRight = 0;  // magnitude of positive mapped roll
    let maxDown = 0;   // magnitude of negative mapped pitch (nose down)
    let maxUp = 0;     // magnitude of positive mapped pitch (nose up)

    if (!rows || rows.length === 0) {
      return { maxLeft, maxRight, maxDown, maxUp };
    }

    const rOff = offsets ? offsets.roll : 0;
    const pOff = offsets ? offsets.pitch : 0;

    for (let i = 0; i < rows.length; i += 1) {
      if (isUninitializedRow(rows[i])) continue;
      const r = mapRollDeg(rows[i], rOff);
      const p = mapPitchDeg(rows[i], pOff);
      if (r < -maxLeft) maxLeft = -r;
      if (r > maxRight) maxRight = r;
      if (p < -maxDown) maxDown = -p;
      if (p > maxUp) maxUp = p;
    }

    return { maxLeft, maxRight, maxDown, maxUp };
  }

  // Centered moving average avoids introducing phase lag against replay cursor / GNSS map
export function movingAverage(arr, windowSize) {
    const n = arr.length;
    if (!windowSize || windowSize <= 1 || n < 3) {
      return arr.slice();
    }
    const half = Math.floor(windowSize / 2);
    const out = new Array(n);
    const prefix = new Array(n + 1);
    prefix[0] = 0;
    for (let i = 0; i < n; i += 1) {
      prefix[i + 1] = prefix[i] + arr[i];
    }
    for (let i = 0; i < n; i += 1) {
      const lo = Math.max(0, i - half);
      const hi = Math.min(n - 1, i + half);
      out[i] = (prefix[hi + 1] - prefix[lo]) / (hi - lo + 1);
    }
    return out;
  }

export function buildAccelSeries(session, smoothWindow) {
    if (!session || !session.rows || session.rows.length === 0) {
      return {
        lon: [],
        lat: [],
        vert: [],
        comb: [],
        maxGas: 0,
        maxBrake: 0,
        maxLeft: 0,
        maxRight: 0,
        maxComb: 0,
        maxVertAbs: 0
      };
    }

    const s = session.series;
    const rawLon = s[IMU_MAPPING.lonAxis];
    const rawLat = s[IMU_MAPPING.latAxis];
    const rawVert = s[IMU_MAPPING.vertAxis];
    const n = rawLon.length;

    const mappedLon = new Array(n);
    const mappedLat = new Array(n);
    const mappedVert = new Array(n);
    for (let i = 0; i < n; i += 1) {
      mappedLon[i] = rawLon[i] * IMU_MAPPING.lonSign;
      mappedLat[i] = rawLat[i] * IMU_MAPPING.latSign;
      mappedVert[i] = rawVert[i] * IMU_MAPPING.vertSign;
    }

    const lon = smoothWindow > 1 ? movingAverage(mappedLon, smoothWindow) : mappedLon;
    const lat = smoothWindow > 1 ? movingAverage(mappedLat, smoothWindow) : mappedLat;
    const vert = smoothWindow > 1 ? movingAverage(mappedVert, smoothWindow) : mappedVert;
    const comb = new Array(n);

    let maxGas = 0;
    let maxBrake = 0;
    let maxLeft = 0;
    let maxRight = 0;
    let maxComb = 0;
    let maxVertAbs = 0;

    for (let i = 0; i < n; i += 1) {
      const lo = lon[i];
      const la = lat[i];
      const ve = Math.abs(vert[i]);
      const c = Math.hypot(lo, la);
      comb[i] = c;
      if (lo > maxGas) maxGas = lo;
      if (-lo > maxBrake) maxBrake = -lo;
      if (la > maxRight) maxRight = la;
      if (-la > maxLeft) maxLeft = -la;
      if (c > maxComb) maxComb = c;
      if (ve > maxVertAbs) maxVertAbs = ve;
    }

    return {
      lon,
      lat,
      vert,
      comb,
      maxGas,
      maxBrake,
      maxLeft,
      maxRight,
      maxComb,
      maxVertAbs
    };
  }

  function niceSymmetricBound(values, steps) {
    let peak = 0;
    for (let i = 0; i < values.length; i += 1) {
      const v = values[i];
      if (v === null || v === undefined || !Number.isFinite(v)) continue;
      const a = Math.abs(v);
      if (a > peak) peak = a;
    }
    const target = peak * 1.15;
    for (let i = 0; i < steps.length; i += 1) {
      if (target <= steps[i]) return steps[i];
    }
    return Math.ceil(target);
  }

export function angleBound(values) {
    return niceSymmetricBound(values, [10, 15, 20, 30, 45, 60, 90]);
  }

export function accelBound(maxAbs, unit) {
    if (unit === 'g') {
      const steps = [0.2, 0.3, 0.4, 0.6, 0.8, 1.0, 1.2, 1.5, 2.0];
      const target = maxAbs * 1.15;
      for (let i = 0; i < steps.length; i += 1) {
        if (target <= steps[i]) return steps[i];
      }
      return Math.ceil(target * 2) / 2;
    }
    const steps = [1, 2, 3, 4, 6, 8, 10, 12, 16, 20];
    const target = maxAbs * 1.15;
    for (let i = 0; i < steps.length; i += 1) {
      if (target <= steps[i]) return steps[i];
    }
    return Math.ceil(target / 2) * 2;
  }

export function toDisplayAccel(arr, unit) {
  if (unit !== 'g') return arr;
  const out = new Array(arr.length);
  for (let i = 0; i < arr.length; i += 1) {
    out[i] = arr[i] / GRAVITY_MS2;
  }
  return out;
}