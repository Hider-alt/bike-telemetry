export function elapsed(ms) {
    const total = Math.max(0, Number.isFinite(ms) ? ms : 0);
    const totalSec = Math.floor(total / 1000);
    const tenths = Math.floor((total % 1000) / 100);
    const hours = Math.floor(totalSec / 3600);
    const mins = Math.floor((totalSec % 3600) / 60);
    const secs = totalSec % 60;
    const mm = String(mins).padStart(2, '0');
    const ss = String(secs).padStart(2, '0');
    if (hours > 0) {
      return `${hours}:${mm}:${ss}.${tenths}`;
    }
    return `${mm}:${ss}.${tenths}`;
  }

export function bytes(value) {
    const n = Number(value) || 0;
    if (n < 1024) return `${n} B`;
    if (n < 1024 * 1024) return `${(n / 1024).toFixed(1)} KB`;
    return `${(n / (1024 * 1024)).toFixed(2)} MB`;
  }

export function dateShort(iso) {
    if (!iso) return '--';
    const d = new Date(iso);
    if (Number.isNaN(d.getTime())) return '--';
    const dd = String(d.getDate()).padStart(2, '0');
    const mm = String(d.getMonth() + 1).padStart(2, '0');
    const hh = String(d.getHours()).padStart(2, '0');
    const mi = String(d.getMinutes()).padStart(2, '0');
    return `${dd}/${mm} ${hh}:${mi}`;
  }

export function distance(meters) {
    const m = Number(meters) || 0;
    if (m >= 1000) {
      return `${(m / 1000).toFixed(2)} km`;
    }
    return `${m.toFixed(1)} m`;
  }

export function num(value, decimals) {
    if (!Number.isFinite(value)) return '--';
    return value.toFixed(decimals);
  }

export function signed(value, decimals) {
  if (!Number.isFinite(value)) return '--';
  const prefix = value > 0 ? '+' : '';
  return `${prefix}${value.toFixed(decimals)}`;
}
