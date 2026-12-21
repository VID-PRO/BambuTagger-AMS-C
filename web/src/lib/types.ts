export interface DeviceMeta {
  name: string;
  version: string;
  repo: string;
  build: string;
  chip: string;
  mac: string;
  uptimeSec: number;
  heapFree: number;
  heapTotal: number;
  psramFree: number;
  psramTotal: number;
  flashUsed: number;
  flashTotal: number;
}

export interface AmsTray {
  trayId: number;
  material: string;
  trayType: string;
  color: string;
  remain: number;
  sub?: string;
  remainingGrams?: number;
  totalGrams?: number;
}

export interface AmsUnit {
  id: number;
  label: string;
  connected: boolean;
  fwVer: string;
  productName: string;
  serial: string;
  temperature: number;
  humidity: number;
  trays: AmsTray[];
}

export interface DetectedAms {
  bits: number;
  count: number;
  units: AmsUnit[];
  configuredUnit: number;
}

export interface SlotInfo {
  slot: number;
  present: boolean;
  uid: string;
  materialType: string;
  detailedType: string;
  color: string;
  colorHex: string;
  remainingGrams: number;
  totalGrams: number;
  nozzleTempMin?: number;
  nozzleTempMax?: number;
  batchNumber: string;
  manufacturer: string;
  tagReadSuccess: boolean;
  // TigerTag extended fields
  productId?: number;
  idType?: number;
  typeLabel?: string;
  colorAlpha?: number;
  color2Hex?: string;
  color3Hex?: string;
  aspects?: string;
  tagIndex?: number;
  tagCount?: number;
  twinTimestamp?: number;
  transmissionDistanceRaw?: number;
  transmissionDistance?: number;
  measureUnit?: string;
  customMessage?: string;
  diameterMm?: number;
  signatureStatus?: string;
}

export interface TigerTagRuntimeStatus {
  syncing: boolean;
  state: number;
  message: string;
  loadedMask: number;
  loaded: Record<string, boolean>;
  counts: Record<string, number>;
  total: Record<string, number>;
}

export interface PrinterSlot {
  slot: number;
  trayType: string;
  material: string;
  color: string;
  remain: number;
  hasSpool: boolean;
  amsConnected: boolean;
  remainingGrams?: number;
  totalGrams?: number;
}

export interface OtaInfo {
  active: boolean;
  progress: number;
  error: string;
}

export interface StatusResponse {
  meta: DeviceMeta;
  wifiConnected: boolean;
  apMode: boolean;
  ipAddress: string;
  deviceName: string;
  mqttConnected: boolean;
  printerOnline: boolean;
  mqttEnabled: boolean;
  bmeOk: boolean;
  temperature?: number;
  humidity?: number;
  detectedAms: DetectedAms;
  slots: SlotInfo[];
  printerSlots: PrinterSlot[];
  ota: OtaInfo;
  tigertag?: TigerTagRuntimeStatus;
}

export interface PrinterConfig {
  ip: string;
  port: number;
  serial: string;
  amsUnit: number;
  accessCodeSet: boolean;
  mqttEnabled: boolean;
  mqttUseTLS: boolean;
  mqttIntervalMs: number;
}

export interface WifiConfig {
  ssid: string;
  passSet: boolean;
  deviceName: string;
}

export interface DisplayConfig {
  layoutVertical: boolean;
}

export interface LedConfig {
  brightness: number;
}

export interface ConfigResponse {
  printer: PrinterConfig;
  wifi: WifiConfig;
  display: DisplayConfig;
  led: LedConfig;
}

export interface PrinterUpdate {
  ip?: string;
  port?: number;
  serial?: string;
  amsUnit?: number;
  accessCode?: string;
  mqttEnabled?: boolean;
  mqttUseTLS?: boolean;
  mqttIntervalMs?: number;
}

export interface WifiUpdate {
  ssid?: string;
  password?: string;
  deviceName?: string;
}

export interface ConfigUpdate {
  printer?: PrinterUpdate;
  wifi?: WifiUpdate;
  display?: Partial<DisplayConfig>;
}

export interface ActionResponse {
  ok: boolean;
  sent?: number;
  error?: string;
  message?: string;
}

export interface ReleaseInfo {
  current: string;
  latest?: string;
  newer?: boolean;
  error?: string;
}

export interface WifiNetwork {
  ssid: string;
  rssi: number;
  auth: number;
  channel: number;
}

export const AMS_LABELS = ['A', 'B', 'C', 'D'] as const;
