/** Formatting helpers shared by the pages. */

export function formatBytes(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes <= 0) return '0 B';
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}

export function formatUptime(sec: number): string {
  const s = Math.max(0, Math.floor(sec));
  const d = Math.floor(s / 86400);
  const h = Math.floor((s % 86400) / 3600);
  const m = Math.floor((s % 3600) / 60);
  if (d > 0) return `${d} T ${h} Std`;
  if (h > 0) return `${h} Std ${m} Min`;
  return `${m} Min ${s % 60} Sek`;
}

export function normalizeHex(hex: string | undefined | null): string | null {
  if (!hex) return null;
  let h = hex.trim();
  if (!h) return null;
  if (h.startsWith('#')) h = h.slice(1);
  if (h.length === 8) h = h.slice(0, 6);
  if (h.length !== 6 || !/^[0-9a-fA-F]{6}$/.test(h)) return null;
  return `#${h.toLowerCase()}`;
}

export function formatTemp(value: number | undefined | null): string {
  if (value === undefined || value === null || !Number.isFinite(value)) return '—';
  return `${(Math.round(value * 10) / 10).toFixed(1)} °C`;
}

export function formatHumidity(value: number | undefined | null): string {
  if (value === undefined || value === null || !Number.isFinite(value)) return '—';
  return `${Math.round(value)} %`;
}

export function remainPercent(slot: { remain?: number; remainingGrams?: number; totalGrams?: number }): number | null {
  if (slot.remain && slot.remain > 0) return Math.min(100, Math.round(slot.remain));
  if (slot.remainingGrams && slot.totalGrams && slot.totalGrams > 0) {
    return Math.min(100, Math.round((slot.remainingGrams / slot.totalGrams) * 100));
  }
  return null;
}

/** TigerTag catalogue product id: 0xFFFFFFFF means standard TigerTag. */
export function formatTigerTagProductId(productId?: number): string | null {
  if (productId === undefined || productId === null || (productId >>> 0) === 0xFFFFFFFF) return null;
  return `0x${(productId >>> 0).toString(16).toUpperCase().padStart(8, '0')}`;
}

/** TigerTag twin tag timestamp: seconds since 2000-01-01 UTC. */
export function formatTigerTagDate(timestamp?: number): string | null {
  if (!timestamp || timestamp <= 0) return null;
  const d = new Date(Date.UTC(2000, 0, 1) + timestamp * 1000);
  return Number.isNaN(d.getTime()) ? null : d.toISOString().slice(0, 10);
}

export function formatTransmissionDistance(raw?: number): string | null {
  if (!raw) return null;
  return (raw / 10).toFixed(1);
}

export function signatureStatusLabel(status?: string): string {
  switch ((status || '').toLowerCase()) {
    case 'valid':
      return 'Gültig (TigerTag+ Certified)';
    case 'invalid':
      return 'Ungültig';
    case 'unverified':
      return 'Nicht prüfbar';
    default:
      return 'Nicht signiert';
  }
}
