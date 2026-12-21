import type { Backend } from './backend';
import { ApiError } from './backend';
import type {
  ActionResponse,
  ConfigResponse,
  ConfigUpdate,
  DeviceMeta,
  LedConfig,
  ReleaseInfo,
  SlotInfo,
  StatusResponse,
} from './types';

const sleep = (ms: number) => new Promise<void>((r) => window.setTimeout(r, ms));

const SLOT_TEMPLATES: Omit<SlotInfo, 'lastSeen' | 'slot'>[] = [
  {
    present: true,
    uid: 'A3F19C2B',
    materialType: 'PLA',
    detailedType: 'PLA Basic',
    color: 'Jade White',
    colorHex: '#F2F2EE',
    remainingGrams: 684,
    totalGrams: 1000,
    nozzleTempMin: 190,
    nozzleTempMax: 230,
    batchNumber: 'GFA00-240611',
    manufacturer: 'Bambu Lab',
    tagReadSuccess: true,
  },
  {
    present: true,
    uid: '7C42E8D1',
    materialType: 'PETG',
    detailedType: 'PETG HF',
    color: 'Schwarz',
    colorHex: '#1B1C1E',
    remainingGrams: 412,
    totalGrams: 1000,
    nozzleTempMin: 230,
    nozzleTempMax: 260,
    batchNumber: 'GFA01-240502',
    manufacturer: 'Bambu Lab',
    tagReadSuccess: true,
  },
  {
    present: false,
    uid: '',
    materialType: '',
    detailedType: '',
    color: '',
    colorHex: '',
    remainingGrams: 0,
    totalGrams: 0,
    batchNumber: '',
    manufacturer: '',
    tagReadSuccess: false,
  },
  {
    present: true,
    uid: 'DE0177AA',
    materialType: 'PLA',
    detailedType: 'Galaxy PLA',
    color: 'Sunset Orange',
    colorHex: '#E8632A',
    remainingGrams: 890,
    totalGrams: 1000,
    nozzleTempMin: 190,
    nozzleTempMax: 230,
    batchNumber: 'TT-2024-118',
    manufacturer: 'TigerTag',
    tagReadSuccess: true,
  },
];

const DEFAULT_CONFIG: ConfigResponse = {
  printer: {
    ip: '192.168.1.50',
    port: 8883,
    serial: '01P00A123456789',
    amsUnit: 0,
    accessCodeSet: true,
    mqttEnabled: true,
    mqttUseTLS: true,
    mqttIntervalMs: 3000,
  },
  wifi: { ssid: 'Demo-WLAN', passSet: true, deviceName: 'bambutagger-ams' },
  display: { layoutVertical: false },
  led: { brightness: 32 },
};

export class MockBackend implements Backend {
  kind = 'demo' as const;
  baseUrl = '';
  private config: ConfigResponse = JSON.parse(JSON.stringify(DEFAULT_CONFIG));
  private slots: SlotInfo[] = SLOT_TEMPLATES.map((s, i) => ({ ...s, slot: i }));
  private version = '1.2.0';
  private latest = 'v1.3.0';
  private startedAt = Date.now();
  private temp = 31.4;
  private humidity = 28.0;
  private printerSlots = [
    { slot: 0, trayType: 'PLA', material: 'PLA Basic', color: 'F2F2EE', remain: 68, hasSpool: true, amsConnected: true, remainingGrams: 684, totalGrams: 1000 },
    { slot: 1, trayType: 'PETG', material: 'PETG HF', color: '1B1C1E', remain: 41, hasSpool: true, amsConnected: true, remainingGrams: 412, totalGrams: 1000 },
    { slot: 2, trayType: '', material: '', color: '000000', remain: 0, hasSpool: false, amsConnected: true },
    { slot: 3, trayType: 'PLA', material: 'Galaxy PLA', color: 'E8632A', remain: 89, hasSpool: true, amsConnected: true, remainingGrams: 890, totalGrams: 1000 },
  ];

  static async create(): Promise<MockBackend> {
    await sleep(40);
    return new MockBackend();
  }

  private meta(): DeviceMeta {
    const uptime = Math.floor((Date.now() - this.startedAt) / 1000) + 5123;
    return {
      name: 'BambuTagger-AMS-C',
      version: this.version,
      repo: 'VID-PRO/BambuTagger-AMS-C',
      build: 'Demo-Simulation',
      chip: 'ESP32-D0WDQ6 rev 1 (Demo)',
      mac: '24:6F:28:AA:BB:CC',
      uptimeSec: uptime,
      heapFree: 148320 - (uptime % 60) * 40,
      heapTotal: 327680,
      psramFree: 0,
      psramTotal: 0,
      flashUsed: 1120000,
      flashTotal: 1310720,
    };
  }

  async getStatus(): Promise<StatusResponse> {
    await sleep(25);
    const units = ['A', 'B', 'C', 'D'].map((label, i) => ({
      id: i,
      label,
      connected: i === 0,
      fwVer: i === 0 ? '00.00.00.31' : '',
      productName: i === 0 ? 'AMS' : '',
      serial: i === 0 ? '00600A000000001' : '',
      temperature: i === 0 ? this.temp : 0,
      humidity: i === 0 ? this.humidity : 0,
      trays: this.printerSlots.map((t, ti) => ({
        trayId: ti,
        material: t.material,
        trayType: t.trayType,
        color: t.color,
        remain: t.remain,
        sub: this.slots[ti]?.present ? this.slots[ti].detailedType : undefined,
        remainingGrams: t.remainingGrams,
        totalGrams: t.totalGrams,
      })),
    }));
    return {
      meta: this.meta(),
      wifiConnected: true,
      apMode: false,
      ipAddress: '192.168.1.87',
      deviceName: this.config.wifi.deviceName,
      mqttConnected: true,
      printerOnline: true,
      mqttEnabled: this.config.printer.mqttEnabled,
      bmeOk: true,
      temperature: this.temp,
      humidity: this.humidity,
      detectedAms: { bits: 1, count: 1, units, configuredUnit: this.config.printer.amsUnit },
      slots: this.slots.map((s) => ({ ...s })),
      printerSlots: this.printerSlots.map((t) => ({ ...t })),
      ota: { active: false, progress: 0, error: '' },
    };
  }

  async getConfig(): Promise<ConfigResponse> {
    await sleep(20);
    return JSON.parse(JSON.stringify(this.config));
  }

  async updateConfig(update: ConfigUpdate) {
    await sleep(250);
    if (update.printer) {
      const p = update.printer;
      if (p.ip !== undefined) this.config.printer.ip = p.ip;
      if (p.port !== undefined) this.config.printer.port = p.port;
      if (p.serial !== undefined) this.config.printer.serial = p.serial;
      if (p.amsUnit !== undefined) this.config.printer.amsUnit = p.amsUnit;
      if (p.accessCode) this.config.printer.accessCodeSet = true;
      if (p.mqttEnabled !== undefined) this.config.printer.mqttEnabled = p.mqttEnabled;
      if (p.mqttUseTLS !== undefined) this.config.printer.mqttUseTLS = p.mqttUseTLS;
      if (p.mqttIntervalMs !== undefined) this.config.printer.mqttIntervalMs = p.mqttIntervalMs;
    }
    if (update.wifi) {
      const w = update.wifi;
      if (w.ssid !== undefined) this.config.wifi.ssid = w.ssid;
      if (w.password) this.config.wifi.passSet = true;
      if (w.deviceName !== undefined) this.config.wifi.deviceName = w.deviceName;
    }
    if (update.display?.layoutVertical !== undefined) this.config.display.layoutVertical = update.display.layoutVertical;
    return { config: JSON.parse(JSON.stringify(this.config)) as ConfigResponse, rebootRequired: true };
  }

  async setLedBrightness(value: number): Promise<LedConfig> {
    await sleep(60);
    this.config.led.brightness = Math.max(0, Math.min(255, Math.round(value)));
    return { ...this.config.led };
  }

  async scanSlots(): Promise<ActionResponse> {
    await sleep(400);
    return { ok: true };
  }

  async sendToPrinter(): Promise<ActionResponse> {
    await sleep(500);
    const sent = this.slots.filter((s) => s.present && s.tagReadSuccess).length;
    return { ok: true, sent };
  }

  async syncPrinter(): Promise<ActionResponse> {
    await sleep(500);
    return { ok: true, message: 'Sync requested' };
  }

  async requestRfid(tray: number): Promise<ActionResponse> {
    await sleep(300);
    if (tray < 0 || tray > 3) throw new ApiError('Ungültiger Tray');
    return { ok: true };
  }

  async checkRelease(): Promise<ReleaseInfo> {
    await sleep(600);
    return { current: this.version, latest: this.latest, newer: this.newer() };
  }

  private newer(): boolean {
    const a = this.latest.replace(/^v/i, '').split('.').map(Number);
    const b = this.version.split('.').map(Number);
    return a[0] * 10000 + a[1] * 100 + a[2] > b[0] * 10000 + b[1] * 100 + b[2];
  }

  async updateFromGithub(): Promise<ActionResponse> {
    await sleep(1200);
    if (!this.newer()) throw new ApiError('Bereits aktuell.');
    this.version = this.latest.replace(/^v/i, '');
    return { ok: true, message: 'OTA update started' };
  }

  async uploadFirmware(file: File, onProgress?: (pct: number) => void): Promise<{ size?: number }> {
    const steps = 10;
    for (let i = 1; i <= steps; i++) {
      await sleep(90);
      onProgress?.(Math.round((i / steps) * 100));
    }
    return { size: file.size };
  }

  async syncTigerTag() {
    await sleep(400);
    return { ok: true, syncing: false, message: 'TigerTag tables are up to date' };
  }

  async reboot(): Promise<void> {
    await sleep(200);
    this.startedAt = Date.now();
  }

  async factoryReset(): Promise<void> {
    await sleep(250);
    this.config = JSON.parse(JSON.stringify(DEFAULT_CONFIG));
    this.startedAt = Date.now();
  }
}
