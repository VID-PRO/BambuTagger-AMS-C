import { ArrowLeftRight, Droplets, Printer, Radio, Server, Thermometer, Wifi, WifiOff } from 'lucide-react';
import { formatHumidity, formatTemp, formatUptime, normalizeHex } from '../lib/format';
import { useAmsc } from '../lib/store';
import { Badge, Spinner } from './ui';

export function ConnectionPill() {
  const k = useAmsc();
  if (k.mode === 'demo') return <Badge tone="warning" dot>DEMO-MODUS</Badge>;
  if (!k.connected) return <Badge tone="danger" dot>GETRENNT</Badge>;
  return <Badge tone="accent" dot>{k.mode === 'remote' ? 'REMOTE ONLINE' : 'AMS-C ONLINE'}</Badge>;
}

function SlotDots({ slots, printerSlots }: { slots: { colorHex: string; present: boolean }[]; printerSlots: { color: string; hasSpool: boolean }[] }) {
  return (
    <div className="amsc-slot-dots" aria-label="Slot-Farben">
      {[0, 1, 2, 3].map((i) => {
        const fromPrinter = normalizeHex(printerSlots[i]?.color);
        const fromSlot = normalizeHex(slots[i]?.colorHex);
        const color = fromPrinter || fromSlot;
        const active = Boolean(color && (slots[i]?.present || printerSlots[i]?.hasSpool));
        return (
          <span key={i} className={`amsc-slot-dot ${active ? 'is-on' : ''}`} style={active && color ? { background: color } : undefined}>
            {i + 1}
          </span>
        );
      })}
    </div>
  );
}

/** Sticky right-hand live status rail (also used in the mobile drawer). */
export function AmscRail({ compact = false }: { compact?: boolean }) {
  const k = useAmsc();
  const s = k.status;
  if (!s) {
    return (
      <aside className={`preview-card card ${compact ? 'is-compact' : ''}`} aria-label="AMS-C-Status">
        <div className="preview-placeholder">
          <Spinner size={26} />
        </div>
      </aside>
    );
  }

  const cfg = k.config;
  const linkOk = s.mqttConnected && s.printerOnline;
  const linkTone = linkOk ? 'accent' : s.mqttConnected ? 'warning' : 'danger';
  const linkLabel = linkOk ? 'Verbunden' : s.mqttConnected ? 'Verbinde …' : 'Getrennt';
  const units = s.detectedAms?.units ?? [];
  const amsLabel = cfg ? `AMS ${['A', 'B', 'C', 'D'][cfg.printer.amsUnit] ?? 'A'}` : 'AMS';
  const host = s.apMode ? s.ipAddress || '192.168.4.1' : s.ipAddress || '—';

  return (
    <aside className={`preview-card card ${compact ? 'is-compact' : ''}`} aria-label="AMS-C-Status">
      <header className="preview-head">
        <div>
          <div className="preview-kicker">LIVE-STATUS</div>
          <div className="preview-title">{compact ? 'Status' : 'AMS-C-Status'}</div>
        </div>
        <ConnectionPill />
      </header>

      <div className="gw-flow" aria-label="Verbindungsweg">
        <div className={`gw-node ${linkOk ? 'is-on' : s.mqttConnected ? 'is-mid' : 'is-off'}`}>
          <span className="gw-node-icon"><Printer size={18} /></span>
          <span className="gw-node-copy">
            <strong>Drucker</strong>
            <span>{cfg ? `${cfg.printer.ip} · ${amsLabel}` : 'Nicht eingerichtet'}</span>
          </span>
        </div>
        <div className="gw-link-line" aria-hidden="true">
          <span className={`gw-link-dot ${linkOk ? 'is-on' : ''}`} />
          <ArrowLeftRight size={14} />
          <span className={`gw-link-dot ${linkOk ? 'is-on' : ''}`} />
        </div>
        <div className="gw-node is-on">
          <span className="gw-node-icon"><Server size={18} /></span>
          <span className="gw-node-copy">
            <strong>AMS-C</strong>
            <span>{s.deviceName} · {host}</span>
          </span>
        </div>
      </div>

      <div className="gw-status-row">
        <div className="gw-status-tile">
          <span className="gw-tile-label">WLAN</span>
          {s.wifiConnected ? (
            <>
              <strong className="gw-tile-value">Verbunden</strong>
              <span className="gw-tile-sub"><Wifi size={13} /> {s.ipAddress}</span>
            </>
          ) : s.apMode ? (
            <>
              <strong className="gw-tile-value">Hotspot-Modus</strong>
              <span className="gw-tile-sub"><Wifi size={13} /> {s.deviceName}</span>
            </>
          ) : (
            <>
              <strong className="gw-tile-value">Getrennt</strong>
              <span className="gw-tile-sub"><WifiOff size={13} /> Kein WLAN</span>
            </>
          )}
        </div>
        <div className="gw-status-tile">
          <span className="gw-tile-label">DRUCKER-LINK</span>
          <strong className={`gw-tile-value tone-text-${linkTone}`}>{linkLabel}</strong>
          <span className="gw-tile-sub">
            <Radio size={13} /> {s.mqttConnected ? 'MQTT verbunden' : s.mqttEnabled ? 'MQTT getrennt' : 'MQTT aus'}
          </span>
        </div>
      </div>

      <div className="preview-divider" />

      <div className="gw-service-list">
        <div className="gw-service-row">
          <span className="gw-service-icon"><Thermometer size={15} /></span>
          <span className="gw-service-copy">
            <strong>Klima (BME280)</strong>
            <span>{s.bmeOk ? `${formatTemp(s.temperature)} · ${formatHumidity(s.humidity)}` : 'Sensor nicht gefunden'}</span>
          </span>
          <Badge tone={s.bmeOk ? 'accent' : 'neutral'}>{s.bmeOk ? 'OK' : '—'}</Badge>
        </div>
        <div className="gw-service-row">
          <span className="gw-service-icon"><Droplets size={15} /></span>
          <span className="gw-service-copy">
            <strong>AMS-Einheiten</strong>
            <span>{s.detectedAms?.count ?? 0} erkannt · konfiguriert: {amsLabel}</span>
          </span>
          <span className="amsc-unit-dots" aria-label="AMS-Einheiten">
            {['A', 'B', 'C', 'D'].map((label, i) => (
              <i key={label} className={units[i]?.connected ? 'is-on' : ''} title={`AMS ${label}`}>{label}</i>
            ))}
          </span>
        </div>
        <div className="gw-service-row">
          <span className="gw-service-icon"><Server size={15} /></span>
          <span className="gw-service-copy">
            <strong>Spulen-Slots</strong>
            <span>{s.slots.filter((x) => x.present).length} von 4 belegt</span>
          </span>
          <SlotDots slots={s.slots} printerSlots={s.printerSlots} />
        </div>
      </div>

      <div className="preview-divider" />

      <div className="gw-mini-meta">
        <div>
          <span>Adresse</span>
          <strong className="mono">{host}</strong>
        </div>
        <div>
          <span>Hostname</span>
          <strong className="mono">{s.deviceName}.local</strong>
        </div>
        <div>
          <span>Firmware</span>
          <strong>v{s.meta.version}</strong>
        </div>
        <div>
          <span>Laufzeit</span>
          <strong>{formatUptime(s.meta.uptimeSec)}</strong>
        </div>
      </div>

      <p className="preview-note">
        {k.mode === 'demo'
          ? 'Live-Simulation im Browser. Über „Gerät verbinden“ spiegelst du ein echtes AMS-C.'
          : 'Spiegelt den Zustand deines BambuTagger-AMS-C in Echtzeit.'}
      </p>
    </aside>
  );
}
