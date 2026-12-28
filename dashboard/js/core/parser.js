import { EXPECTED_COLUMNS, CAN_COLUMNS, IMU_MAPPING } from './config.js';
import { elapsed } from './formatters.js';

  function toNum(raw) {
    if (raw === null || raw === undefined || raw === '') return 0;
    const n = Number(raw);
    return Number.isFinite(n) ? n : 0;
  }

  function haversineMeters(lat1, lon1, lat2, lon2) {
    const earthRadiusM = 6371000;
    const toRad = Math.PI / 180;
    const dLat = (lat2 - lat1) * toRad;
    const dLon = (lon2 - lon1) * toRad;
    const a =
      Math.sin(dLat / 2) * Math.sin(dLat / 2) +
      Math.cos(lat1 * toRad) * Math.cos(lat2 * toRad) *
      Math.sin(dLon / 2) * Math.sin(dLon / 2);
    return 2 * earthRadiusM * Math.atan2(Math.sqrt(a), Math.sqrt(1 - a));
  }

  function detectSchema(fields) {
    if (!Array.isArray(fields) || fields.length !== EXPECTED_COLUMNS.length) {
      return 'unknown';
    }
    for (let i = 0; i < EXPECTED_COLUMNS.length; i += 1) {
      const clean = String(fields[i] || '').replace(/^\uFEFF/, '').trim();
      if (clean !== EXPECTED_COLUMNS[i]) {
        return 'unknown';
      }
    }
    return 'telemetry-v1';
  }

export function hasValidGpsFix(row) {
    return (
      row &&
      row.gps_valid === 1 &&
      !(row.lat === 0 && row.lon === 0) &&
      Number.isFinite(row.lat) &&
      Number.isFinite(row.lon)
    );
  }

export function parseCsv(csvText) {
    if (typeof window.Papa === 'undefined') {
      throw new Error('PapaParse non caricato dal CDN.');
    }

    const parsed = window.Papa.parse(csvText, {
      header: true,
      skipEmptyLines: true,
      dynamicTyping: false,
      transformHeader: (header) => header.replace(/^\uFEFF/, '').trim()
    });

    if (parsed.errors && parsed.errors.length > 0 && (!parsed.data || parsed.data.length === 0)) {
      throw new Error(`Errore parsing CSV: ${parsed.errors[0].message}`);
    }

    const fields = (parsed.meta && parsed.meta.fields) || [];
    const schema = detectSchema(fields);
    if (schema !== 'telemetry-v1') {
      throw new Error(`Schema CSV non supportato ("${schema}"). Attese le 27 colonne di telemetry-v1.`);
    }

    const rawRows = parsed.data || [];
    if (rawRows.length === 0) {
      throw new Error('Il file CSV non contiene righe dati.');
    }

    const count = rawRows.length;
    const rows = new Array(count);
    const labels = new Array(count);
    const relMsArr = new Array(count);

    // Pre-extracted columnar arrays for ECharts
    const series = {};
    for (let c = 0; c < EXPECTED_COLUMNS.length; c += 1) {
      series[EXPECTED_COLUMNS[c]] = new Array(count);
    }

    const validGpsIndices = [];
    let hasCanData = false;
    let firstTs = null;
    let maxCanSpeed = 0;
    let maxGpsSpeed = 0;
    let maxRpm = 0;
    let maxThrottle = 0;
    let maxAbsRoll = 0;
    let maxCoolant = 0;
    let distanceM = 0;
    let prevValidLat = null;
    let prevValidLon = null;

    for (let i = 0; i < count; i += 1) {
      const r = rawRows[i];
      const ts = toNum(r.timestamp_ms);
      if (firstTs === null) firstTs = ts;
      const relMs = Math.max(0, ts - firstTs);

      const obj = {
        _idx: i,
        timestamp_ms: ts,
        relMs,
        roll_deg: toNum(r.roll_deg),
        pitch_deg: toNum(r.pitch_deg),
        yaw_deg: toNum(r.yaw_deg),
        quat_r: toNum(r.quat_r),
        quat_i: toNum(r.quat_i),
        quat_j: toNum(r.quat_j),
        quat_k: toNum(r.quat_k),
        acc_x: toNum(r.acc_x),
        acc_y: toNum(r.acc_y),
        acc_z: toNum(r.acc_z),
        lat: toNum(r.lat),
        lon: toNum(r.lon),
        gps_speed_kmh: toNum(r.gps_speed_kmh),
        altitude_m: toNum(r.altitude_m),
        sats: toNum(r.sats),
        gps_valid: toNum(r.gps_valid),
        gps_new: toNum(r.gps_new),
        rpm: toNum(r.rpm),
        can_speed_kmh: toNum(r.can_speed_kmh),
        gear: toNum(r.gear),
        throttle_pct: toNum(r.throttle_pct),
        engine_load_pct: toNum(r.engine_load_pct),
        coolant_temp_c: toNum(r.coolant_temp_c),
        iat_temp_c: toNum(r.iat_temp_c),
        baro_kpa: toNum(r.baro_kpa),
        ecu_voltage_v: toNum(r.ecu_voltage_v)
      };

      rows[i] = obj;
      relMsArr[i] = relMs;
      labels[i] = elapsed(relMs);

      for (let c = 0; c < EXPECTED_COLUMNS.length; c += 1) {
        const col = EXPECTED_COLUMNS[c];
        series[col][i] = obj[col];
      }

      if (!hasCanData) {
        for (let c = 0; c < CAN_COLUMNS.length; c += 1) {
          if (obj[CAN_COLUMNS[c]] !== 0) {
            hasCanData = true;
            break;
          }
        }
      }

      if (obj.can_speed_kmh > maxCanSpeed) maxCanSpeed = obj.can_speed_kmh;
      if (obj.gps_speed_kmh > maxGpsSpeed) maxGpsSpeed = obj.gps_speed_kmh;
      if (obj.rpm > maxRpm) maxRpm = obj.rpm;
      if (obj.throttle_pct > maxThrottle) maxThrottle = obj.throttle_pct;
      const absRoll = Math.abs(obj[IMU_MAPPING.rollAxis] || 0);
      if (absRoll > maxAbsRoll) maxAbsRoll = absRoll;
      if (obj.coolant_temp_c > maxCoolant) maxCoolant = obj.coolant_temp_c;

      if (hasValidGpsFix(obj)) {
        validGpsIndices.push(i);
        if (prevValidLat !== null) {
          if (obj.lat !== prevValidLat || obj.lon !== prevValidLon) {
            distanceM += haversineMeters(prevValidLat, prevValidLon, obj.lat, obj.lon);
          }
        }
        prevValidLat = obj.lat;
        prevValidLon = obj.lon;
      }
    }

    const durationMs = count > 1 ? relMsArr[count - 1] : 0;

    return {
      schema,
      rows,
      labels,
      relMsArr,
      series,
      validGpsIndices,
      stats: {
        schema,
        rowCount: count,
        durationMs,
        distanceM,
        validGpsCount: validGpsIndices.length,
        hasCanData,
        maxCanSpeed,
        maxGpsSpeed,
        maxRpm,
        maxThrottle,
        maxAbsRoll,
        maxCoolant
      }
    };
  }

  // Binary search returning row index closest to targetRelMs
export function findIndexByRelMs(relMsArr, targetRelMs) {
    const n = relMsArr.length;
    if (n === 0) return 0;
    if (targetRelMs <= relMsArr[0]) return 0;
    if (targetRelMs >= relMsArr[n - 1]) return n - 1;

    let lo = 0;
    let hi = n - 1;
    while (lo <= hi) {
      const mid = (lo + hi) >> 1;
      const v = relMsArr[mid];
      if (v === targetRelMs) return mid;
      if (v < targetRelMs) lo = mid + 1;
      else hi = mid - 1;
    }

    const left = Math.max(0, hi);
    const right = Math.min(n - 1, lo);
    return Math.abs(relMsArr[left] - targetRelMs) <= Math.abs(relMsArr[right] - targetRelMs)
      ? left
      : right;
  }
