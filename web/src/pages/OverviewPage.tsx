import { useEffect, useRef, useState } from 'react';
import { ArrowRight, Droplets, Radio, RefreshCw, ScanLine, Send, Thermometer, Wifi } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow, ProgressBar, Slider } from '../components/ui';
import { AMS_LABELS } from '../lib/types';
import {
  formatBytes,
  formatHumidity,
  formatTemp,
  formatTigerTagDate,
  formatTigerTagProductId,
  formatTransmissionDistance,
  formatUptime,
  normalizeHex,
  remainPercent,
  signatureStatusLabel,
} from '../lib/format';
import { useAmsc } from '../lib/store';

function StatTile({
  label,
  value,
  sub,
  tone,
}: {
  label: string;
  value: React.ReactNode;
  sub?: React.ReactNode;
  tone?: 'accent' | 'warning' | 'danger';
}) {
  return (
    <div className="stat-tile">
      <div className="stat-label">{label}</div>
      <div className={`stat-value ${tone ? `tone-text-${tone}` : ''}`}>{value}</div>
      {sub && <div className="stat-sub">{sub}</div>}
    </div>
  );
}

export function OverviewPage() {
  const k = useAmsc();
  const s = k.status;
  const cfg = k.config;
  const [brightness, setBrightness] = useState(32);
  const brightTimer = useRef<number | null>(null);
  const [busy, setBusy] = useState<'scan' | 'send' | 'sync' | null>(null);
  const [ttBusy, setTtBusy] = useState(false);

  useEffect(() => {
    if (cfg) setBrightness(cfg.led.brightness);
  }, [cfg?.led.brightness]);

  useEffect(() => {
    return () => {
      if (brightTimer.current) window.clearTimeout(brightTimer.current);
    };
  }, []);

  if (!s || !cfg) return <PageLoading />;

  const bmeOk = s.bmeOk;
  const configuredLabel = AMS_LABELS[cfg.printer.amsUnit] ?? 'A';
  const slotCount = s.slots.filter((x) => x.present).length;
  const amsSlotCount = s.printerSlots.filter((x) => x.hasSpool && x.amsConnected).length;
  const units = (s.detectedAms?.units ?? []).filter((u) => u.connected);
  const linkOk = s.mqttConnected && s.printerOnline;
  const tt = s.tigertag;

  const syncTigerTag = async () => {
    if (!k.backend || ttBusy) return;
    setTtBusy(true);
    try {
      const r = await k.backend.syncTigerTag();
      k.toast(r.message || (r.ok ? 'TigerTag-Aktualisierung gestartet' : 'TigerTag-Aktualisierung fehlgeschlagen'), r.ok ? 'info' : 'error');
      await k.refresh();
    } catch (e) {
      k.toast(e instanceof Error ? e.message : String(e), 'error');
    } finally {
      setTtBusy(false);
    }
  };

  const applyBrightness = (v: number) => {
    setBrightness(v);
    if (brightTimer.current) window.clearTimeout(brightTimer.current);
    brightTimer.current = window.setTimeout(() => void k.setLedBrightness(v), 180);
  };

  const run = async (kind: 'scan' | 'send' | 'sync') => {
    setBusy(kind);
    try {
      if (kind === 'scan') await k.scanSlots();
      else if (kind === 'send') await k.sendToPrinter();
      else await k.syncPrinter();
    } finally {
      setBusy(null);
    }
  };

  const linkBadge = linkOk ? (
    <Badge tone="accent" dot>Online</Badge>
  ) : s.mqttConnected ? (
    <Badge tone="warning" dot>Verbinde …</Badge>
  ) : (
    <Badge tone={s.mqttEnabled ? 'danger' : 'muted'} dot>{s.mqttEnabled ? 'Getrennt' : 'MQTT aus'}</Badge>
  );

  return (
    <>
      <PageHeader
        eyebrow="ÜBERSICHT"
        title={
          <>
            Vier Spulen. <span className="accent">Immer im Blick.</span>
          </>
        }
        lead="Live-Daten der RC522-Leser, AMS-Fächer und des BME280 – dazu Werkzeuge, um Tags neu zu scannen und direkt an den Drucker zu senden."
      />

      {!s.wifiConnected && s.apMode && (
        <Callout tone="info" title="Hotspot-Modus aktiv">
          Verbinde dein Gerät mit dem WLAN <strong>{s.deviceName}</strong> (offen) und öffne <code>http://{s.ipAddress || '192.168.4.1'}</code>. Unter{' '}
          <a className="inline-link" href="#/network">
            Netzwerk <ArrowRight size={13} />
          </a>{' '}
          richtest du dein Heim-WLAN ein.
        </Callout>
      )}

      <Card className="hero-status">
        <div className="hero-status-top">
          <div>
            <div className="eyebrow">AMS-C</div>
            <h2 className="hero-name">{s.deviceName}</h2>
            <div className="muted small">
              v{s.meta.version} · {s.deviceName}.local · {s.apMode && !s.wifiConnected ? 'Hotspot' : s.ipAddress || '—'}
            </div>
          </div>
          <div className="hero-status-right">{linkBadge}</div>
        </div>

        <div className="meta-grid">
          <MetaRow
            label="WLAN"
            value={s.wifiConnected ? <Badge tone="accent" dot>Verbunden · {s.ipAddress}</Badge> : s.apMode ? <Badge tone="warning" dot>Hotspot-Modus</Badge> : <Badge tone="danger" dot>Getrennt</Badge>}
          />
          <MetaRow label="MQTT" value={s.mqttConnected ? <Badge tone="accent" dot>Verbunden</Badge> : <Badge tone={s.mqttEnabled ? 'danger' : 'muted'} dot>{s.mqttEnabled ? 'Getrennt' : 'Deaktiviert'}</Badge>} />
          <MetaRow label="Drucker" value={s.printerOnline ? <Badge tone="accent" dot>Online</Badge> : <Badge tone="muted" dot>Offline</Badge>} />
          <MetaRow label="Konfiguriertes AMS" value={`AMS ${configuredLabel}`} />
          <MetaRow label="Erkannte AMS-Einheiten" value={String(s.detectedAms?.count ?? 0)} />
          <MetaRow label="Belegte AMS-Slots" value={`${amsSlotCount} / 4`} />
        </div>

        <div className="hero-actions">
          <Button variant="outline" icon={<ScanLine size={16} />} onClick={() => void run('scan')} loading={busy === 'scan'}>
            Slots scannen
          </Button>
          <Button icon={<Send size={16} />} onClick={() => void run('send')} loading={busy === 'send'} disabled={!s.mqttConnected}>
            An Drucker senden
          </Button>
          <Button variant="outline" icon={<RefreshCw size={16} />} onClick={() => void run('sync')} loading={busy === 'sync'} disabled={!s.mqttConnected}>
            Vom Drucker sync
          </Button>
          <span className="muted small">
            {s.mqttConnected ? 'Senden und Synchronisieren nutzen die aktive MQTT-Verbindung.' : 'Senden/Sync benötigen eine MQTT-Verbindung zum Drucker.'}
          </span>
        </div>
      </Card>

      <div className="stat-grid">
        <StatTile label="Temperatur" value={bmeOk ? formatTemp(s.temperature) : '—'} sub={bmeOk ? 'BME280' : 'Sensor nicht erkannt'} tone={bmeOk ? undefined : 'warning'} />
        <StatTile label="Luftfeuchte" value={bmeOk ? formatHumidity(s.humidity) : '—'} sub={bmeOk ? 'BME280' : 'Sensor nicht erkannt'} />
        <StatTile label="AMS-Einheiten" value={String(s.detectedAms?.count ?? 0)} sub={`Konfiguriert: AMS ${configuredLabel}`} tone={(s.detectedAms?.count ?? 0) > 0 ? 'accent' : undefined} />
        <StatTile label="Lokale NFC-Tags" value={`${slotCount} / 4`} sub={s.slots.filter((x) => x.present && x.tagReadSuccess).length + ' erfolgreich dekodiert'} />
        <StatTile label="Firmware" value={`v${s.meta.version}`} sub={s.meta.build} />
        <StatTile label="Laufzeit" value={formatUptime(s.meta.uptimeSec)} sub="Seit dem letzten Start" />
        <StatTile label="Freier Heap" value={formatBytes(s.meta.heapFree)} sub={`von ${formatBytes(s.meta.heapTotal)}`} tone={s.meta.heapFree < 30000 ? 'warning' : undefined} />
        <StatTile label="IP-Adresse" value={<span className="mono stat-mono">{s.ipAddress || '—'}</span>} sub={s.wifiConnected ? 'Heimnetzwerk (STA)' : s.apMode ? 'Hotspot 192.168.4.1' : 'Offline'} />
      </div>

      <Card
        eyebrow="RC522 · SPULEN-SLOTS"
        title="Gelesene NFC-Tags"
        subtitle="Jeder Slot entspricht einem RC522-Leser. Bambu-Tags, TigerTag, OpenTag3D, OpenSpool und SpoolEase werden automatisch erkannt."
        action={
          <Button variant="outline" size="sm" icon={<ScanLine size={14} />} onClick={() => void run('scan')} loading={busy === 'scan'}>
            Neu scannen
          </Button>
        }
      >
        <div className="amsc-slot-grid">
          {s.slots.map((slot) => {
            const hex = normalizeHex(slot.colorHex);
            const color2 = normalizeHex(slot.color2Hex);
            const color3 = normalizeHex(slot.color3Hex);
            const pct = slot.totalGrams > 0 ? Math.round((slot.remainingGrams / slot.totalGrams) * 100) : null;
            const productIdLabel = formatTigerTagProductId(slot.productId);
            const tigerDate = formatTigerTagDate(slot.twinTimestamp);
            const td = formatTransmissionDistance(slot.transmissionDistanceRaw);
            const weightUnit = slot.measureUnit || 'g';
            return (
              <article key={slot.slot} className={`amsc-slot-card ${slot.present ? '' : 'is-empty'}`}>
                <header className="amsc-slot-head">
                  <div className="amsc-slot-title">
                    <span className="amsc-swatch" style={{ background: slot.present && hex ? hex : undefined }} />
                    <div>
                      <span className="amsc-slot-label">Slot {slot.slot + 1}</span>
                      <strong>{slot.present ? slot.materialType || slot.detailedType || 'Spule' : 'Kein Tag'}</strong>
                    </div>
                  </div>
                  {slot.present ? (
                    slot.tagReadSuccess ? (
                      <Badge tone="accent" dot>Tag gelesen</Badge>
                    ) : (
                      <Badge tone="danger" dot>Lesefehler</Badge>
                    )
                  ) : (
                    <Badge tone="muted" dot>Leer</Badge>
                  )}
                </header>

                {slot.present ? (
                  <>
                    {slot.detailedType && <div className="amsc-slot-type">{slot.detailedType}</div>}
                    <div className="amsc-slot-rows">
                      <div><span>Farbe</span><strong>{hex || slot.color || '—'}</strong></div>
                      {color2 && (
                        <div>
                          <span>Farbe 2</span>
                          <strong><span className="amsc-swatch" style={{ background: color2, marginRight: 6 }} />{color2}</strong>
                        </div>
                      )}
                      {color3 && (
                        <div>
                          <span>Farbe 3</span>
                          <strong><span className="amsc-swatch" style={{ background: color3, marginRight: 6 }} />{color3}</strong>
                        </div>
                      )}
                      {slot.colorAlpha !== undefined && slot.colorAlpha > 0 && slot.colorAlpha !== 255 && (
                        <div><span>Alpha</span><strong className="mono">0x{slot.colorAlpha.toString(16).toUpperCase().padStart(2, '0')}</strong></div>
                      )}
                      <div><span>UID</span><strong className="mono">{slot.uid || '—'}</strong></div>
                      <div><span>Hersteller</span><strong>{slot.manufacturer || '—'}</strong></div>
                      {slot.typeLabel && <div><span>Tag-Typ</span><strong>{slot.typeLabel}</strong></div>}
                      {slot.aspects && <div><span>Aspekt</span><strong>{slot.aspects}</strong></div>}
                      {productIdLabel && <div><span>Produkt-ID</span><strong className="mono">{productIdLabel}</strong></div>}
                      {slot.diameterMm !== undefined && slot.diameterMm > 0 && (
                        <div><span>Durchmesser</span><strong>{Number(slot.diameterMm).toFixed(2)} mm</strong></div>
                      )}
                      {td && <div><span>TD (HueForge)</span><strong>{td}</strong></div>}
                      {tigerDate && <div><span>Herstellung</span><strong>{tigerDate}</strong></div>}
                      {slot.tagCount !== undefined && slot.tagCount > 0 && (
                        <div><span>Tag</span><strong>{slot.tagIndex || '?'} / {slot.tagCount}</strong></div>
                      )}
                      <div><span>Charge</span><strong className="mono">{slot.batchNumber || '—'}</strong></div>
                      {(slot.nozzleTempMin || slot.nozzleTempMax) ? (
                        <div><span>Düse</span><strong>{slot.nozzleTempMin}–{slot.nozzleTempMax} °C</strong></div>
                      ) : null}
                      {slot.customMessage && <div><span>Nachricht</span><strong>{slot.customMessage}</strong></div>}
                      {typeof slot.detailedType === 'string' && slot.detailedType.indexOf('TigerTag') === 0 && (
                        <div><span>Signatur</span><strong>{signatureStatusLabel(slot.signatureStatus)}</strong></div>
                      )}
                    </div>
                    {slot.totalGrams > 0 && (
                      <div className="amsc-slot-weight">
                        <div className="amsc-slot-weight-head">
                          <span>Restmenge</span>
                          <strong>{slot.remainingGrams} {weightUnit} / {slot.totalGrams} {weightUnit}{pct !== null ? ` · ${pct} %` : ''}</strong>
                        </div>
                        <ProgressBar value={slot.remainingGrams} max={slot.totalGrams} tone={pct !== null && pct < 15 ? 'warning' : 'accent'} />
                      </div>
                    )}
                  </>
                ) : (
                  <div className="amsc-slot-empty">
                    <span>Kein NFC-Tag erkannt.</span>
                    <span className="muted small">Spule auflegen oder „Neu scannen“ auslösen.</span>
                  </div>
                )}
              </article>
            );
          })}
        </div>
      </Card>

      <Card
        eyebrow="TIGERTAG · ONLINE-DATENBANK"
        title="Tabellen & Signaturprüfung"
        action={
          <div className="inline-flex gap-sm">
            <Badge tone={tt?.loadedMask ? 'accent' : 'neutral'} dot>
              {tt?.syncing ? 'Synchronisiert…' : tt?.loadedMask ? 'Online-Cache aktiv' : 'Eingebettet'}
            </Badge>
            <Button variant="outline" size="sm" icon={<RefreshCw size={14} />} onClick={() => void syncTigerTag()} loading={ttBusy} disabled={!s.wifiConnected}>
              Online aktualisieren
            </Button>
          </div>
        }
      >
        <div className="meta-grid">
          <MetaRow label="Status" value={tt?.message || 'Eingebaute Tabellen (offline)'} />
          <MetaRow label="Quelle" value={s.wifiConnected ? 'api.tigertag.io (GitHub-Fallback)' : 'Keine WLAN-Verbindung'} />
          <MetaRow label="Marken" value={tt?.loaded?.brands ? `${tt.counts.brands} / ${tt.total.brands}` : String(tt?.total?.brands ?? 200)} />
          <MetaRow label="Materialien" value={tt?.loaded?.materials ? `${tt.counts.materials} / ${tt.total.materials}` : String(tt?.total?.materials ?? 117)} />
          <MetaRow label="Aspekte" value={tt?.loaded?.aspects ? `${tt.counts.aspects} / ${tt.total.aspects}` : String(tt?.total?.aspects ?? 25)} />
          <MetaRow label="Signaturprüfung" value="ECDSA-P256 · lokal geprüft (TigerTag+ Certified)" />
        </div>
        <p className="muted small">
          Die Referenztabellen werden automatisch per last_update-Manifest abgeglichen und nur bei Änderungen neu geladen.
          Ohne WLAN bleiben die eingebetteten Tabellen und der letzte Cache aktiv; Signaturen werden lokal auf dem Gerät geprüft.
        </p>
      </Card>

      <Card
        eyebrow="DRUCKER · AMS"
        title="Live-Daten vom Drucker"
        subtitle="Tray-Typ, Material, Farbe und Füllstand werden per MQTT vom Drucker gelesen."
        action={
          <Button variant="outline" size="sm" icon={<RefreshCw size={14} />} onClick={() => void run('sync')} loading={busy === 'sync'} disabled={!s.mqttConnected}>
            Vom Drucker sync
          </Button>
        }
      >
        {!s.mqttConnected ? (
          <Callout tone={s.mqttEnabled ? 'warning' : 'info'} title={s.mqttEnabled ? 'MQTT ist nicht verbunden' : 'MQTT ist deaktiviert'}>
            {s.mqttEnabled
              ? 'Prüfe Drucker-IP, Port, Zugangscode und Seriennummer auf der Drucker-Seite. Sobald die Verbindung steht, erscheinen hier die AMS-Fächer.'
              : 'Aktiviere MQTT auf der Drucker-Seite, um AMS- und Druckerdaten zu empfangen.'}{' '}
            <a className="inline-link" href="#/printer">
              Zu den Druckereinstellungen <ArrowRight size={13} />
            </a>
          </Callout>
        ) : units.length === 0 ? (
          <div className="empty-panel">
            <Radio size={26} />
            <strong>Noch keine AMS-Daten empfangen</strong>
            <span className="muted small">Klicke auf „Vom Drucker sync“, um den aktuellen Status abzufragen.</span>
          </div>
        ) : (
          <div className="amsc-ams-grid">
            {units.map((unit) => {
              const isConfigured = unit.id === cfg.printer.amsUnit;
              const slotsForUnit = unit.id === cfg.printer.amsUnit ? s.printerSlots : [];
              return (
                <section key={unit.id} className={`amsc-ams-card ${unit.connected ? '' : 'is-off'} ${isConfigured ? 'is-configured' : ''}`}>
                  <header className="amsc-ams-head">
                    <div className="amsc-ams-title">
                      <span className="amsc-ams-letter">{unit.label}</span>
                      <div>
                        <strong>AMS {unit.label}</strong>
                        <span className="muted small">
                          {unit.connected
                            ? [unit.productName || 'AMS', unit.fwVer ? `FW ${unit.fwVer}` : '', unit.serial ? `SN ${unit.serial}` : ''].filter(Boolean).join(' · ')
                            : 'Nicht erkannt'}
                        </span>
                      </div>
                    </div>
                    <div className="amsc-ams-badges">
                      {isConfigured && <Badge tone="accent">Konfiguriert</Badge>}
                      {unit.connected ? (
                        <Badge tone="accent" dot>Verbunden</Badge>
                      ) : (
                        <Badge tone="muted" dot>Offline</Badge>
                      )}
                    </div>
                  </header>

                  {unit.connected ? (
                    <>
                      {(unit.temperature > 0 || unit.humidity > 0) && (
                        <div className="amsc-ams-climate">
                          <span><Thermometer size={13} /> {formatTemp(unit.temperature)}</span>
                          <span><Droplets size={13} /> {formatHumidity(unit.humidity)}</span>
                        </div>
                      )}
                      <div className="amsc-tray-grid">
                        {unit.trays.map((tray) => {
                          const color = normalizeHex(tray.color);
                          const hasSpool = Boolean(tray.trayType && tray.trayType.length > 0);
                          const pct = remainPercent(tray);
                          const localSlot = slotsForUnit.find((x) => x.slot === tray.trayId);
                          const grams = localSlot?.remainingGrams ?? tray.remainingGrams;
                          const total = localSlot?.totalGrams ?? tray.totalGrams;
                          return (
                            <div key={tray.trayId} className={`amsc-tray ${hasSpool ? '' : 'is-empty'}`}>
                              <div className="amsc-tray-top">
                                <span className="amsc-tray-slot">Slot {tray.trayId + 1}</span>
                                {hasSpool ? (
                                  <span className="amsc-tray-type">{tray.trayType}</span>
                                ) : (
                                  <span className="muted small">Leer</span>
                                )}
                                <span className="amsc-tray-swatch" style={{ background: hasSpool && color ? color : undefined }} />
                              </div>
                              {hasSpool && (
                                <>
                                  <div className="amsc-tray-material">{tray.material || tray.sub || '—'}</div>
                                  {tray.sub && tray.material && tray.sub !== tray.material && (
                                    <div className="muted small">{tray.sub}</div>
                                  )}
                                  <div className="amsc-tray-foot">
                                    <span>{pct !== null ? `${pct} %` : 'Füllstand unbekannt'}</span>
                                    {grams && total ? <span>{grams} / {total} g</span> : null}
                                  </div>
                                  {pct !== null && <ProgressBar value={pct} tone={pct < 15 ? 'warning' : 'accent'} />}
                                  <button
                                    type="button"
                                    className="link-btn subtle amsc-tray-btn"
                                    onClick={() => void k.requestRfid(tray.trayId)}
                                    disabled={!s.mqttConnected}
                                  >
                                    RFID abfragen
                                  </button>
                                </>
                              )}
                            </div>
                          );
                        })}
                      </div>
                    </>
                  ) : (
                    <div className="amsc-ams-empty muted small">Dieses AMS-Fach meldet keine Daten.</div>
                  )}
                </section>
              );
            })}
          </div>
        )}
      </Card>

      <div className="two-col">
        <Card
          eyebrow="LEDs"
          title="Helligkeit der WS2812-LEDs"
          subtitle="Vier LEDs zeigen die Farbe der Slots am Gerät – die Helligkeit wird sofort übernommen."
        >
          <Slider
            label="Helligkeit"
            value={brightness}
            min={0}
            max={255}
            step={1}
            format={(v) => `${v} / 255`}
            onChange={applyBrightness}
            hint="0 = LEDs aus, 255 = maximale Helligkeit."
          />
          <div className="amsc-led-preview">
            {s.slots.map((slot, i) => {
              const hex = normalizeHex(slot.colorHex) || normalizeHex(s.printerSlots[i]?.color);
              return (
                <span key={slot.slot} className="amsc-led-preview-item">
                  <i style={{ background: hex || '#1f2424', opacity: Math.max(0.15, brightness / 255) }} />
                  Slot {i + 1}
                </span>
              );
            })}
          </div>
        </Card>

        <Card eyebrow="SCHNELLZUGRIFF" title="Gerät & Verbindung" subtitle="Alle Einstellungen an einem Ort.">
          <div className="meta-grid">
            <MetaRow label="Hostname" value={`${s.deviceName}.local`} mono />
            <MetaRow label="IP-Adresse" value={s.ipAddress || '—'} mono />
            <MetaRow label="Drucker-IP" value={cfg.printer.ip} mono />
            <MetaRow label="Drucker-Port" value={String(cfg.printer.port)} />
            <MetaRow label="MQTT-Intervall" value={`${Math.round(cfg.printer.mqttIntervalMs / 1000)} s`} />
            <MetaRow label="TFT-Layout" value={cfg.display.layoutVertical ? 'Vertikal' : 'Horizontal'} />
          </div>
          <div className="hero-actions">
            <a className="btn btn-primary btn-md" href="#/printer">
              <span>Drucker &amp; MQTT</span>
            </a>
            <a className="btn btn-ghost btn-md" href="#/network">
              <span>Netzwerk &amp; Hotspot</span>
            </a>
            <a className="btn btn-ghost btn-md" href="#/firmware">
              <span>Firmware &amp; Update</span>
            </a>
          </div>
        </Card>
      </div>
    </>
  );
}
