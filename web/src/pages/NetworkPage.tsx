import { useEffect, useRef, useState } from 'react';
import { ExternalLink, Globe, Router, Save, Wifi, WifiOff } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow, TextField } from '../components/ui';
import { useAmsc } from '../lib/store';

const HOST_RE = /^[A-Za-z][A-Za-z0-9-]{2,31}$/;

export function NetworkPage() {
  const k = useAmsc();
  const s = k.status;
  const w = k.config?.wifi;

  const [ssid, setSsid] = useState('');
  const [pass, setPass] = useState('');
  const [deviceName, setDeviceName] = useState('');
  const [touched, setTouched] = useState(false);
  const [saving, setSaving] = useState(false);
  const passRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    if (!w) return;
    setSsid(w.ssid);
    setDeviceName(w.deviceName);
  }, [w?.ssid, w?.deviceName]);

  if (!s || !w) return <PageLoading />;

  const hostError = !deviceName.trim()
    ? 'Der Gerätename darf nicht leer sein.'
    : !HOST_RE.test(deviceName.trim())
      ? '3–32 Zeichen: Buchstaben, Ziffern und Bindestriche; muss mit einem Buchstaben beginnen.'
      : undefined;
  const canSave = Boolean(deviceName.trim() && !saving);

  const save = async () => {
    setTouched(true);
    if (hostError) return;
    setSaving(true);
    try {
      const wifi: Parameters<typeof k.updateConfig>[0]['wifi'] = {
        ssid: ssid.trim(),
        deviceName: deviceName.trim(),
      };
      if (pass.length > 0) wifi.password = pass;
      await k.updateConfig({ wifi });
      setPass('');
    } catch {
      /* toast shown by store */
    } finally {
      setSaving(false);
    }
  };

  const apActive = s.apMode && !s.wifiConnected;

  return (
    <>
      <PageHeader
        eyebrow="NETZWERK · WLAN & HOTSPOT"
        title={
          <>
            Verbunden. <span className="accent">Und immer erreichbar.</span>
          </>
        }
        lead="Das AMS-C verbindet sich mit deinem 2,4-GHz-WLAN. Ohne WLAN-Zugang öffnet es automatisch seinen eigenen Hotspot samt Captive Portal."
      />

      <Card
        eyebrow="AKTUELLER STATUS"
        title={s.wifiConnected ? 'Mit dem Heimnetzwerk verbunden' : apActive ? 'Hotspot-Modus aktiv' : 'Nicht verbunden'}
        action={
          s.wifiConnected ? (
            <Badge tone="accent" dot>WLAN verbunden</Badge>
          ) : apActive ? (
            <Badge tone="warning" dot>Hotspot aktiv</Badge>
          ) : (
            <Badge tone="danger" dot>Offline</Badge>
          )
        }
      >
        <div className="meta-grid">
          <MetaRow label="WLAN" value={s.wifiConnected ? w.ssid || 'Verbunden' : '—'} />
          <MetaRow label="IP-Adresse" value={s.ipAddress || '—'} mono />
          <MetaRow
            label="Hostname"
            value={
              s.wifiConnected ? (
                <a className="inline-link" href={`http://${s.deviceName}.local`} target="_blank" rel="noreferrer">
                  http://{s.deviceName}.local <ExternalLink size={12} />
                </a>
              ) : (
                `${s.deviceName}.local`
              )
            }
          />
          <MetaRow label="Gerätename" value={s.deviceName} />
          <MetaRow label="Hotspot" value={apActive ? `Aktiv · ${s.deviceName}` : 'Inaktiv'} />
          <MetaRow label="Hotspot-IP" value={apActive ? s.ipAddress || '192.168.4.1' : '192.168.4.1'} mono />
          <MetaRow label="Hotspot-Sicherheit" value="WPA2 (Passwort 987654321)" />
          <MetaRow label="Modus" value={s.wifiConnected ? 'WLAN (STA)' : apActive ? 'Hotspot (AP)' : 'Offline'} />
        </div>
        {apActive && (
          <Callout tone="info" title="So erreichst du das AMS-C im Hotspot-Modus">
            Verbinde dein Gerät mit dem WLAN <strong>{s.deviceName}</strong> (Passwort <code>987654321</code>) und öffne <code>http://{s.ipAddress || '192.168.4.1'}</code> im Browser.
          </Callout>
        )}
        {s.wifiConnected && (
          <Callout tone="success" title="WLAN verbunden">
            Das AMS-C ist im Heimnetzwerk unter <code>http://{s.deviceName}.local</code> und <code>http://{s.ipAddress}</code> erreichbar.
          </Callout>
        )}
      </Card>

      <Card
        eyebrow="WLAN EINRICHTEN"
        title="Heimnetzwerk & Gerätename"
        subtitle="Wähle das 2,4-GHz-Netzwerk, in dem auch dein Drucker hängt. Leer lassen für reinen Hotspot-Betrieb."
      >
        <div className="form-grid">
          <TextField
            label="Netzwerkname (SSID)"
            value={ssid}
            onChange={(e) => setSsid(e.target.value)}
            placeholder="Name deines WLANs – leer = nur Hotspot"
            autoComplete="off"
            spellCheck={false}
            hint="Nur 2,4 GHz wird unterstützt."
          />
          <TextField
            ref={passRef}
            label="WLAN-Passwort"
            type="password"
            value={pass}
            onChange={(e) => setPass(e.target.value)}
            placeholder={w.passSet ? '•••••••• (gespeichert)' : 'Passwort eingeben'}
            autoComplete="new-password"
            hint="Leer lassen, um das gespeicherte Passwort zu behalten."
          />
          <TextField
            label="Gerätename / Hostname"
            value={deviceName}
            onChange={(e) => setDeviceName(e.target.value.toLowerCase())}
            error={touched ? hostError : undefined}
            hint={`mDNS: http://${(deviceName || 'bambutagger-ams').toLowerCase()}.local · Hotspot-SSID im AP-Modus`}
            autoComplete="off"
            spellCheck={false}
          />
        </div>
        <div className="hero-actions">
          <Button icon={<Wifi size={16} />} onClick={() => void save()} loading={saving} disabled={!canSave}>
            Speichern &amp; neu starten
          </Button>
          <span className="muted small">Änderungen werden nach einem Neustart des Geräts aktiv.</span>
        </div>
        <div className="help-grid">
          <div className="help-item">
            <span className="help-icon"><Globe size={16} /></span>
            <div>
              <strong>mDNS &amp; Hostname</strong>
              <span className="muted small">Der Gerätename wird als DHCP-Hostname, mDNS-Name und (im AP-Modus) als WLAN-Name verwendet.</span>
            </div>
          </div>
          <div className="help-item">
            <span className="help-icon"><WifiOff size={16} /></span>
            <div>
              <strong>Hotspot-Fallback</strong>
              <span className="muted small">Kann das konfigurierte WLAN nicht erreicht werden, öffnet das Gerät nach 15 Sekunden seinen Hotspot und versucht weiter alle 30 Sekunden die WLAN-Verbindung.</span>
            </div>
          </div>
        </div>
      </Card>

      <Card
        eyebrow="HOTSPOT"
        title="Captive Portal"
        subtitle="Im Hotspot-Modus leitet ein DNS-Server alle Anfragen auf die Konfigurationsseite um."
        action={<Badge tone={apActive ? 'accent' : 'neutral'} dot>{apActive ? 'Aktiv' : 'Inaktiv'}</Badge>}
      >
        <div className="meta-grid">
          <MetaRow label="Hotspot-Name (SSID)" value={s.deviceName} mono />
          <MetaRow label="Verschlüsselung" value="Offen (kein Passwort)" />
          <MetaRow label="Adresse" value="http://192.168.4.1" mono />
          <MetaRow label="Verhalten" value="Automatisch ohne WLAN-Konfiguration oder nach Verbindungsfehler" />
        </div>
        <div className="ap-preview">
          <Router size={16} />
          <span>
            Hotspot: <strong>{s.deviceName}</strong> · IP <code>192.168.4.1</code> · {apActive ? 'aktuell aktiv' : 'wird bei fehlendem WLAN automatisch aktiviert'}
          </span>
        </div>
      </Card>
    </>
  );
}
