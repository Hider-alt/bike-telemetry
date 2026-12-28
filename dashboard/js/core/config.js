const STORAGE_KEY_BASEMAP = 'bt_basemap';
export const REPLAY_SPEEDS = Object.freeze([1, 2, 5]);
export const GRAVITY_MS2 = 9.80665;

// Physical sensor-to-bike mounting mapping (adjust axes/signs after on-bike verification)
export const IMU_MAPPING = Object.freeze({
    // Orientation axes (swap to 'pitch_deg' / 'roll_deg' if the IMU is mounted rotated 90°)
    rollAxis: 'pitch_deg',  // 'roll_deg' | 'pitch_deg'
    rollSign: 1,            // +1: > 0 means lean right; -1: > 0 means lean left
    pitchAxis: 'roll_deg',  // 'pitch_deg' | 'roll_deg'
    pitchSign: 1,           // +1: > 0 means nose up (acceleration/wheelie); -1: > 0 means nose down (braking/dive)

    // Body-frame linear acceleration axes (SH2_LINEAR_ACCELERATION)
    lonAxis: 'acc_x',       // 'acc_x' | 'acc_y'
    lonSign: -1,            // +1: > 0 means acceleration, -1: > 0 means braking
    latAxis: 'acc_y',       // 'acc_x' | 'acc_y'
    latSign: -1,            // +1: > 0 means rightward lateral accel, -1: leftward
    vertAxis: 'acc_z',
    vertSign: 1,            // +1: > 0 means upward vertical accel

    // Deadzone below which attitude/acceleration labels read neutral
    angleDeadzoneDeg: 0.5,
    accelDeadzoneMs2: 0.08
  });

export const EXPECTED_COLUMNS = Object.freeze([
    'timestamp_ms',
    'roll_deg',
    'pitch_deg',
    'yaw_deg',
    'quat_r',
    'quat_i',
    'quat_j',
    'quat_k',
    'acc_x',
    'acc_y',
    'acc_z',
    'lat',
    'lon',
    'gps_speed_kmh',
    'altitude_m',
    'sats',
    'gps_valid',
    'gps_new',
    'rpm',
    'can_speed_kmh',
    'gear',
    'throttle_pct',
    'engine_load_pct',
    'coolant_temp_c',
    'iat_temp_c',
    'baro_kpa',
    'ecu_voltage_v'
  ]);

export const CAN_COLUMNS = Object.freeze([
    'rpm',
    'can_speed_kmh',
    'gear',
    'throttle_pct',
    'engine_load_pct',
    'coolant_temp_c',
    'iat_temp_c',
    'baro_kpa',
    'ecu_voltage_v'
  ]);

export const EMPTY_ROW = Object.freeze({
    _idx: 0,
    timestamp_ms: 0,
    relMs: 0,
    roll_deg: 0,
    pitch_deg: 0,
    yaw_deg: 0,
    quat_r: 0,
    quat_i: 0,
    quat_j: 0,
    quat_k: 0,
    acc_x: 0,
    acc_y: 0,
    acc_z: 0,
    lat: 0,
    lon: 0,
    gps_speed_kmh: 0,
    altitude_m: 0,
    sats: 0,
    gps_valid: 0,
    gps_new: 0,
    rpm: 0,
    can_speed_kmh: 0,
    gear: 0,
    throttle_pct: 0,
    engine_load_pct: 0,
    coolant_temp_c: 0,
    iat_temp_c: 0,
    baro_kpa: 0,
    ecu_voltage_v: 0
  });

export const EMPTY_STATS = Object.freeze({
    schema: '',
    rowCount: 0,
    durationMs: 0,
    distanceM: 0,
    validGpsCount: 0,
    hasCanData: false,
    maxCanSpeed: 0,
    maxGpsSpeed: 0,
    maxRpm: 0,
    maxThrottle: 0,
    maxAbsRoll: 0,
    maxCoolant: 0
  });

  const SATELLITE_STYLE = {
    version: 8,
    sources: {
      'esri-world-imagery': {
        type: 'raster',
        tiles: [
          'https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}'
        ],
        tileSize: 256,
        maxzoom: 18,
        attribution: 'Tiles &copy; Esri &mdash; Source: Esri, Maxar, Earthstar Geographics'
      }
    },
    layers: [
      {
        id: 'esri-world-imagery-layer',
        type: 'raster',
        source: 'esri-world-imagery',
        minzoom: 0,
        maxzoom: 22
      }
    ]
  };

export const BASEMAPS = Object.freeze([
    {
      id: 'dark',
      label: 'Scuro',
      style: 'https://basemaps.cartocdn.com/gl/dark-matter-gl-style/style.json'
    },
    {
      id: 'satellite',
      label: 'Satellite',
      style: SATELLITE_STYLE
    },
    {
      id: 'street',
      label: 'Stradale',
      style: 'https://tiles.openfreemap.org/styles/liberty'
    }
  ]);

export const ROUTE_COLOR_OPTIONS = Object.freeze([
    { key: 'can_speed_kmh', label: 'Velocità CAN (km/h)', unit: 'km/h', decimals: 1, requiresCan: true },
    { key: 'gps_speed_kmh', label: 'Velocità GPS (km/h)', unit: 'km/h', decimals: 1, requiresCan: false },
    { key: 'rpm', label: 'RPM', unit: 'rpm', decimals: 0, requiresCan: true },
    { key: 'throttle_pct', label: 'Gas (%)', unit: '%', decimals: 1, requiresCan: true },
    { key: 'abs_roll_deg', label: 'Piega (°)', unit: '°', decimals: 1, requiresCan: false },
    { key: 'altitude_m', label: 'Altitudine (m)', unit: 'm', decimals: 1, requiresCan: false }
  ]);

  const COLOR_STOPS = Object.freeze([
    { t: 0.0, rgb: [59, 108, 148] },   // muted steel blue
    { t: 0.35, rgb: [91, 155, 213] },  // slate blue
    { t: 0.6, rgb: [77, 182, 172] },   // teal
    { t: 0.82, rgb: [224, 164, 88] },  // amber
    { t: 1.0, rgb: [209, 105, 105] }   // muted red
  ]);

export function interpolateColor(t) {
    const clamped = Math.max(0, Math.min(1, Number.isFinite(t) ? t : 0));
    let left = COLOR_STOPS[0];
    let right = COLOR_STOPS[COLOR_STOPS.length - 1];
    for (let i = 0; i < COLOR_STOPS.length - 1; i += 1) {
      if (clamped >= COLOR_STOPS[i].t && clamped <= COLOR_STOPS[i + 1].t) {
        left = COLOR_STOPS[i];
        right = COLOR_STOPS[i + 1];
        break;
      }
    }
    const span = right.t - left.t || 1;
    const f = (clamped - left.t) / span;
    const r = Math.round(left.rgb[0] + (right.rgb[0] - left.rgb[0]) * f);
    const g = Math.round(left.rgb[1] + (right.rgb[1] - left.rgb[1]) * f);
    const b = Math.round(left.rgb[2] + (right.rgb[2] - left.rgb[2]) * f);
    return `rgb(${r}, ${g}, ${b})`;
  }

export const COLOR_GRADIENT_CSS =
    'linear-gradient(90deg, ' +
    COLOR_STOPS.map((s) => `rgb(${s.rgb[0]},${s.rgb[1]},${s.rgb[2]}) ${Math.round(s.t * 100)}%`).join(', ') +
    ')';

export function loadBasemapId() {
  try {
    const saved = window.localStorage.getItem(STORAGE_KEY_BASEMAP);
    if (saved && BASEMAPS.some((b) => b.id === saved)) {
      return saved;
    }
  } catch (_err) {
    // Ignore storage errors
  }
  return BASEMAPS[0].id;
}

export function saveBasemapId(id) {
  try {
    window.localStorage.setItem(STORAGE_KEY_BASEMAP, id);
  } catch (_err) {
    // Ignore storage errors
  }
}
