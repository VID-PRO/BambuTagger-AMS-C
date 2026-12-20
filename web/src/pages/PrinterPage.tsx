import { useEffect, useState } from 'react';
import { KeyRound, LayoutTemplate, Radio, RotateCcw, Save, Server } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow, TextField, Toggle } from '../components/ui';
import { AMS_LABELS } from '../lib/types';
import { useAmsc } from '../lib/store';

const IPV4_RE = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/;
function validIpv4(ip: string): boolean {
  const m = IPV4_RE.exec(ip.trim());
  if (!m) return false;
  return m.slice(1).every((p) => Number(p) >= 0 && Number(p) <= 255);
}

export function PrinterPage() {
  const k = useAmsc();
  const s = k.status;
  const cfg = k.config?.printer;
  const disp = k.config?.display;

  const [ip, setIp] = useState('');
  const [port, setPort] = useState('8883');
  const [serial, setSerial] = useState('');
  const [code, setCode] = useState('');
  const [amsUnit, setAmsUnit] = useState(0);
  const [mqttEnabled, setMqttEnabled] = useState(true);
  const [mqttUseTLS, setMqttUseTLS] = useState(true);
  const [intervalMs, setIntervalMs] = useState('3000');
  const [layoutVertical, setLayoutVertical] = useState(false);
  const [touched, setTouched] = useState(false);
  const [saving, setSaving] = useState(false);

  useEffect(() => {
    if (!cfg || !disp) return;
    setIp(cfg.ip);
    setPort(String(cfg.port));
    setSerial(cfg.serial);
    setAmsUnit(cfg.amsUnit);
    setMqttEnabled(cfg.mqttEnabled);
    setMqttUseTLS(cfg.mqttUseTLS);
    setIntervalMs(String(cfg.mqttIntervalMs));
    setLayoutVertical(disp.layoutVertical);
  }, [cfg?.ip, cfg?.port, cfg?.serial, cfg?.amsUnit, cfg?.mqttEnabled, cfg?.mqttUseTLS, cfg?.mqttIntervalMs, disp?.layoutVertical]);

  if (!s || !cfg || !disp) return <PageLoading />;

  const ipError = touched && !ip.trim()
    ? 'Bitte die IP-Adresse des Druckers angeben.'
    : touched && !validIpv4(ip)
      ? 'Ungültige IPv4-Adresse, z. B. 192.168.1.50.'
      : undefined;
  const portNum = Number(port);
  const portError = touched && (!Number.isInteger(portNum) || portNum < 1 || portNum > 65535)
    ? 'Port zwischen 1 und 65535 angeben (Standard: 8883).'
    : undefined;
  const serialError = touched && serial.trim() !== '' && !/^[A-Za-z0-9]{3,31}$/.test(serial.trim())
    ? '3–31 Zeichen, nur Buchstaben und Ziffern – oder leer lassen.'
    : undefined;
  const intervalNum = Number(intervalMs);
  const intervalError = touched && (!Number.isInteger(intervalNum) || intervalNum < 500 || intervalNum > 600000)
    ? 'Intervall zwischen 500 und 600000 ms angeben.'
    : undefined;
  const canSave = Boolean(ip.trim() && port && intervalMs && !saving);

  const save = async () => {
    setTouched(true);
    if (!validIpv4(ip) || portError || serialError || intervalError) return;
    setSaving(true);
    try {
      const printer: Parameters<typeof k.updateConfig>[0]['printer'] = {
        ip: ip.trim(),
        port: portNum,
        serial: serial.trim(),
        amsUnit,
        mqttEnabled,
        mqttUseTLS,
        mqttIntervalMs: intervalNum,
      };
      if (code.trim()) printer.accessCode = code.trim();
      await k.updateConfig({ printer, display: { layoutVertical } });
      setCode('');
    } catch {
      /* toast shown by store */
    } finally {
      setSaving(false);
    }
  };

  const resetForm = () => {
    setIp(cfg.ip);
    setPort(String(cfg.port));
    setSerial(cfg.serial);
    setAmsUnit(cfg.amsUnit);
    setMqttEnabled(cfg.mqttEnabled);
    setMqttUseTLS(cfg.mqttUseTLS);
    setIntervalMs(String(cfg.mqttIntervalMs));
    setLayoutVertical(disp.layoutVertical);
    setCode('');
    setTouched(false);
  };

  const units = s.detectedAms?.units ?? [];
  const linkBadge = s.mqttConnected && s.printerOnline ? (
    <Badge tone="accent" dot>Online</Badge>
  ) : s.mqttConnected ? (
    <Badge tone="warning" dot>Verbinde …</Badge>
  ) : (
    <Badge tone={cfg.mqttEnabled ? 'danger' : 'muted'} dot>{cfg.mqttEnabled ? 'Getrennt' : 'MQTT aus'}</Badge>
  );

  return (
    <>
      <PageHeader
        eyebrow="DRUCKER · MQTT & AMS"
        title={
          <>
            Drucker <span className="accent">verbinden.</span>
          </>
        }
        lead="Das AMS-C liest den Druckerstatus über verschlüsseltes MQTT und sendet erkannte Spulendaten als AMS-Filamentkonfiguration zurück."
      />

      <Card eyebrow="VERBINDUNGSSTATUS" title={`${cfg.ip}:${cfg.port}`} action={linkBadge}>
        <div className="meta-grid">
          <MetaRow label="Drucker-IP" value={cfg.ip} mono />
          <MetaRow label="Port" value={String(cfg.port)} />
          <MetaRow label="Seriennummer" value={cfg.serial || '—'} mono />
          <MetaRow label="Zugangscode" value={cfg.accessCodeSet ? 'Gespeichert' : 'Nicht gesetzt'} />
          <MetaRow label="MQTT" value={cfg.mqttEnabled ? (s.mqttConnected ? 'Aktiv · verbunden' : 'Aktiv · getrennt') : 'Deaktiviert'} />
          <MetaRow label="TLS" value={cfg.mqttUseTLS ? 'Aktiviert' : 'Deaktiviert (Klartext)'} />
          <MetaRow label="Konfiguriertes AMS" value={`AMS ${AMS_LABELS[cfg.amsUnit] ?? 'A'}`} />
          <MetaRow
            label="Erkannte AMS-Einheiten"
            value={
              <span className="amsc-unit-dots">
                {AMS_LABELS.map((label, i) => (
                  <i key={label} className={units[i]?.connected ? 'is-on' : ''} title={`AMS ${label}`}>{label}</i>
                ))}
              </span>
            }
          />
        </div>
        {cfg.mqttEnabled && !s.mqttConnected && (
          <Callout tone="warning" title="Keine MQTT-Verbindung zum Drucker">
            Prüfe, ob der Drucker eingeschaltet und im LAN-Modus ist, die IP-Adresse stimmt und Seriennummer sowie Zugangscode korrekt sind. Nach Änderungen das Gerät neu starten lassen.
          </Callout>
        )}
        {cfg.mqttEnabled && s.mqttConnected && !s.printerOnline && (
          <Callout tone="info" title="MQTT verbunden – warte auf Druckerdaten">
            Die Verbindung steht, der Drucker hat aber noch keinen Statusbericht gesendet. Auf der Übersicht kannst du „Vom Drucker sync“ auslösen.
          </Callout>
        )}
      </Card>

      <Card
        eyebrow="EINSTELLUNGEN"
        title="Drucker & MQTT"
        subtitle="Der Zugangscode wird nur auf dem Gerät gespeichert und nie im Klartext an den Browser zurückgegeben."
      >
        <div className="form-grid">
          <TextField
            label="Drucker-IP-Adresse"
            placeholder="z. B. 192.168.1.50"
            value={ip}
            onChange={(e) => setIp(e.target.value)}
            error={ipError}
            autoComplete="off"
            spellCheck={false}
          />
          <TextField
            label="MQTT-Port"
            type="number"
            min={1}
            max={65535}
            value={port}
            onChange={(e) => setPort(e.target.value)}
            error={portError}
            hint="Bambu Lab: 8883 (TLS) bzw. 1883 ohne TLS."
          />
          <TextField
            label="Zugangscode"
            type="password"
            placeholder={cfg.accessCodeSet ? '•••••••• (gespeichert)' : '8-stelliger Zugangscode'}
            value={code}
            onChange={(e) => setCode(e.target.value)}
            autoComplete="new-password"
            hint="Leer lassen, um den gespeicherten Code nicht zu ändern."
          />
          <TextField
            label="Seriennummer (SN)"
            placeholder="z. B. 01P00A123456789"
            value={serial}
            onChange={(e) => setSerial(e.target.value.toUpperCase())}
            error={serialError}
            autoComplete="off"
            spellCheck={false}
            className="mono-input"
          />
          <label className="field">
            <span className="field-label">AMS-Einheit</span>
            <select className="input" value={amsUnit} onChange={(e) => setAmsUnit(Number(e.target.value))}>
              {AMS_LABELS.map((label, i) => (
                <option key={label} value={i}>
                  AMS {label}
                </option>
              ))}
            </select>
            <span className="field-hint">Welche AMS-Einheit soll gelesen und beschrieben werden?</span>
          </label>
          <TextField
            label="MQTT-Update-Intervall (ms)"
            type="number"
            min={500}
            max={600000}
            value={intervalMs}
            onChange={(e) => setIntervalMs(e.target.value)}
            error={intervalError}
            hint="Standard: 3000 ms. Wie oft Spulendaten an den Drucker gesendet werden."
          />
          <label className="field">
            <span className="field-label">TFT-Layout</span>
            <select className="input" value={layoutVertical ? 'vertical' : 'horizontal'} onChange={(e) => setLayoutVertical(e.target.value === 'vertical')}>
              <option value="horizontal">Horizontal (Standard)</option>
              <option value="vertical">Vertikal</option>
            </select>
            <span className="field-hint">Anordnung der Slots auf dem 240×240-Display.</span>
          </label>
        </div>

        <div className="stack-col amsc-switches">
          <Toggle
            label="MQTT aktivieren"
            hint="Sendet Spulendaten an den Drucker und liest AMS-Statusdaten. Ohne MQTT bleibt nur die lokale NFC-Anzeige."
            checked={mqttEnabled}
            onChange={setMqttEnabled}
          />
          <Toggle
            label="MQTT über TLS"
            hint="Bambu-Lab-Drucker im LAN nutzen in der Regel Port 8883 mit TLS. Für lokale Broker ggf. deaktivieren."
            checked={mqttUseTLS}
            onChange={setMqttUseTLS}
            disabled={!mqttEnabled}
          />
        </div>

        <div className="hero-actions">
          <Button icon={<Save size={16} />} onClick={() => void save()} loading={saving} disabled={!canSave}>
            Speichern &amp; neu starten
          </Button>
          <Button variant="ghost" icon={<RotateCcw size={15} />} onClick={resetForm} disabled={saving}>
            Zurücksetzen
          </Button>
          <span className="muted small">Änderungen werden nach einem Neustart des Geräts aktiv.</span>
        </div>

        <div className="help-grid">
          <div className="help-item">
            <span className="help-icon"><KeyRound size={16} /></span>
            <div>
              <strong>Wo finde ich den Zugangscode?</strong>
              <span className="muted small">Drucker: Einstellungen → Netzwerk → Zugangscode (8 Ziffern). Der LAN-Only-Modus muss aktiviert sein.</span>
            </div>
          </div>
          <div className="help-item">
            <span className="help-icon"><Radio size={16} /></span>
            <div>
              <strong>Wofür die AMS-Einheit?</strong>
              <span className="muted small">Das AMS-C übernimmt die Rolle des gewählten AMS-Fachs: Seine vier RC522-Slots werden als Tray 1–4 an den Drucker gemeldet.</span>
            </div>
          </div>
          <div className="help-item">
            <span className="help-icon"><LayoutTemplate size={16} /></span>
            <div>
              <strong>TFT-Layout</strong>
              <span className="muted small">Horizontal zeigt Slots und AMS nebeneinander, vertikal untereinander – passend zur Einbaulage.</span>
            </div>
          </div>
          <div className="help-item">
            <span className="help-icon"><Server size={16} /></span>
            <div>
              <strong>Bleibt alles lokal?</strong>
              <span className="muted small">Ja. Das AMS-C spricht ausschließlich mit dem Drucker im lokalen Netzwerk – keine Cloud-Anmeldung nötig.</span>
            </div>
          </div>
        </div>
      </Card>
    </>
  );
}
