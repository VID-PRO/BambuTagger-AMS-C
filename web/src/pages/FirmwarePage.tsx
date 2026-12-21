import { useCallback, useEffect, useState } from 'react';
import { CloudDownload, Cpu, FileUp, HardDrive, RefreshCw, RotateCcw, ShieldAlert, Wifi } from 'lucide-react';
import { PageHeader, PageLoading } from '../components/PageHeader';
import { Badge, Button, Callout, Card, MetaRow, Modal, ProgressBar, TextField } from '../components/ui';
import { formatBytes, formatUptime } from '../lib/format';
import { useAmsc } from '../lib/store';
import type { ReleaseInfo } from '../lib/types';

const sleep = (ms: number) => new Promise<void>((r) => window.setTimeout(r, ms));
type GhPhase = 'idle' | 'checking' | 'starting' | 'installing' | 'done' | 'error';
type UpPhase = 'idle' | 'uploading' | 'installing' | 'done' | 'error';

const normVer = (v: string) => v.replace(/^v/i, '');

export function FirmwarePage() {
  const k = useAmsc();
  const s = k.status;

  const [release, setRelease] = useState<ReleaseInfo | null>(null);
  const [ghPhase, setGhPhase] = useState<GhPhase>('idle');
  const [ghError, setGhError] = useState<string | null>(null);
  const [upFile, setUpFile] = useState<File | null>(null);
  const [upPhase, setUpPhase] = useState<UpPhase>('idle');
  const [upPct, setUpPct] = useState(0);
  const [upError, setUpError] = useState<string | null>(null);
  const [upDoneSize, setUpDoneSize] = useState<number | null>(null);

  const [rebootOpen, setRebootOpen] = useState(false);
  const [resetOpen, setResetOpen] = useState(false);
  const [resetText, setResetText] = useState('');
  const [resetting, setResetting] = useState(false);

  const checkRelease = useCallback(
    async (silent = false) => {
      if (!silent) setGhError(null);
      setGhPhase((p) => (p === 'installing' || p === 'starting' ? p : 'checking'));
      try {
        const r = await k.checkRelease();
        setRelease(r);
        if (r.error || !r.latest) {
          setGhError(r.error ? `GitHub-Abfrage fehlgeschlagen (${r.error}).` : 'Kein Release gefunden.');
        } else {
          setGhError(null);
        }
        setGhPhase((p) => (p === 'installing' || p === 'starting' ? p : 'idle'));
      } catch (e) {
        setGhError(e instanceof Error ? e.message : String(e));
        setGhPhase((p) => (p === 'installing' || p === 'starting' ? p : 'error'));
      }
    },
    [k],
  );

  useEffect(() => {
    void checkRelease(true);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  if (!s) return <PageLoading />;
  const m = s.meta;
  const heapUsed = m.heapTotal - m.heapFree;
  const psramUsed = m.psramTotal - m.psramFree;
  const busyGh = ghPhase === 'starting' || ghPhase === 'installing';
  const busyUp = upPhase === 'uploading' || upPhase === 'installing';
  const busy = busyGh || busyUp;
  const hasUpdate = Boolean(release?.newer && release?.latest);

  const installFromFile = async () => {
    const backend = k.backend;
    if (!backend || !upFile || busyUp) return;
    if (!/\.bin$/i.test(upFile.name)) {
      setUpError('Bitte eine Firmware-Datei mit der Endung .bin auswählen.');
      setUpPhase('error');
      return;
    }
    setUpError(null);
    setUpDoneSize(null);
    setUpPct(0);
    setUpPhase('uploading');
    try {
      const res = await k.uploadFirmware(upFile, (p) => setUpPct(p));
      setUpPct(100);
      setUpPhase('installing');
      await sleep(1500);
      const t0 = Date.now();
      let sawOffline = false;
      while (Date.now() - t0 < 120000) {
        try {
          await backend.getStatus();
          if (sawOffline || k.mode === 'demo') break;
        } catch {
          sawOffline = true;
        }
        await sleep(800);
      }
      await k.refresh();
      setUpDoneSize(res.size ?? upFile.size);
      setUpPhase('done');
      k.toast('Firmware-Update per Upload erfolgreich abgeschlossen', 'ok');
    } catch (e) {
      setUpError(e instanceof Error ? e.message : String(e));
      setUpPhase('error');
      void k.refresh();
    }
  };

  const installFromGithub = async () => {
    const backend = k.backend;
    if (!backend) return;
    setGhError(null);
    setGhPhase('starting');
    try {
      await k.updateFromGithub();
      setGhPhase('installing');
      const target = release?.latest || '';
      const t0 = Date.now();
      let sawOffline = false;
      let back = false;
      let versionNow = s.meta.version;
      await sleep(1200);
      while (Date.now() - t0 < 180000) {
        try {
          const st = await backend.getStatus();
          versionNow = st.meta.version;
          if (target && normVer(versionNow) === normVer(target)) {
            back = true;
            break;
          }
          if (sawOffline || k.mode === 'demo' || Date.now() - t0 > 12000) {
            back = true;
            break;
          }
        } catch {
          sawOffline = true;
        }
        await sleep(1000);
      }
      if (!back) {
        throw new Error('Das Gerät hat sich nach dem Update nicht wieder gemeldet. Bitte prüfen, ob es neu gestartet ist, und die Seite neu laden.');
      }
      await k.refresh();
      if (target && normVer(versionNow) !== normVer(target)) {
        throw new Error(`Das Update wurde nicht übernommen – installiert ist weiterhin v${versionNow}. Läuft bereits die neueste Version oder ist das Update fehlgeschlagen?`);
      }
      setRelease((r) => (r ? { ...r, current: versionNow, newer: false } : r));
      setGhPhase('done');
      k.toast('Firmware-Update erfolgreich abgeschlossen', 'ok');
    } catch (e) {
      setGhError(e instanceof Error ? e.message : String(e));
      setGhPhase('error');
      void k.refresh();
    }
  };

  const doReset = async () => {
    if (resetText.trim().toUpperCase() !== 'RESET') return;
    setResetting(true);
    try {
      await k.factoryReset();
      setResetOpen(false);
      setResetText('');
    } finally {
      setResetting(false);
    }
  };

  return (
    <>
      <PageHeader
        eyebrow="FIRMWARE · OTA & DIAGNOSE"
        title={
          <>
            Aktuell bleiben. <span className="accent">Ohne USB-Kabel.</span>
          </>
        }
        lead="Prüfe GitHub auf eine neue Version und installiere sie direkt auf dem AMS-C. Das TFT zeigt den Fortschritt, danach startet das Gerät automatisch neu."
      />

      <div className="two-col">
        <Card eyebrow="SYSTEM" title="Gerät & Version" action={<Badge tone="accent">v{m.version}</Badge>}>
          <div className="meta-grid">
            <MetaRow label="Firmware" value={`BambuTagger-AMS-C ${m.version}`} />
            <MetaRow label="Repository" value={m.repo} mono />
            <MetaRow label="Build" value={m.build} mono />
            <MetaRow label="Prozessor" value={m.chip} />
            <MetaRow label="MAC-Adresse" value={m.mac} mono />
            <MetaRow label="Laufzeit" value={formatUptime(m.uptimeSec)} />
            <MetaRow label="Hostname" value={`${s.deviceName}.local`} mono />
            <MetaRow label="IP-Adresse" value={s.ipAddress || '—'} mono />
          </div>
        </Card>

        <Card eyebrow="RESSOURCEN" title="Speicher">
          <div className="res-list">
            <div className="res-row">
              <div className="res-head">
                <span><Cpu size={14} /> Interner RAM</span>
                <span className="mono small">{formatBytes(heapUsed)} / {formatBytes(m.heapTotal)}</span>
              </div>
              <ProgressBar value={heapUsed} max={m.heapTotal} tone={heapUsed / m.heapTotal > 0.85 ? 'warning' : 'accent'} />
            </div>
            {m.psramTotal > 0 && (
              <div className="res-row">
                <div className="res-head">
                  <span><HardDrive size={14} /> PSRAM</span>
                  <span className="mono small">{formatBytes(psramUsed)} / {formatBytes(m.psramTotal)}</span>
                </div>
                <ProgressBar value={psramUsed} max={m.psramTotal} tone={psramUsed / m.psramTotal > 0.85 ? 'warning' : 'accent'} />
              </div>
            )}
            <div className="res-row">
              <div className="res-head">
                <span><FileUp size={14} /> App-Partition</span>
                <span className="mono small">{formatBytes(m.flashUsed)} / {formatBytes(m.flashTotal)}</span>
              </div>
              <ProgressBar value={m.flashUsed} max={m.flashTotal} tone={m.flashUsed / m.flashTotal > 0.88 ? 'warning' : 'accent'} />
            </div>
          </div>
          <Callout tone="info" title="OTA-Fortschritt auf dem TFT">
            Während des Updates zeigt das 1,3-Zoll-Display den Download- und Schreibfortschritt an. Das Gerät währenddessen nicht vom Strom trennen.
          </Callout>
        </Card>
      </div>

      <Card
        eyebrow="GITHUB-RELEASE"
        title="Firmware-Update"
        subtitle="Prüft das neueste Release auf GitHub und installiert die passende BambuTagger-AMS.bin direkt auf dem AMS-C."
        action={
          <Button
            variant="outline"
            size="sm"
            icon={<RefreshCw size={14} />}
            onClick={() => void checkRelease()}
            loading={ghPhase === 'checking'}
            disabled={busy}
          >
            Erneut prüfen
          </Button>
        }
      >
        <div className="rel-row">
          <div className="rel-versions">
            <div className="rel-version">
              <span className="field-label">Installiert</span>
              <strong>v{m.version}</strong>
            </div>
            <div className="rel-version">
              <span className="field-label">Neuestes Release</span>
              <strong className="tone-text-accent">
                {release?.latest ? release.latest : ghPhase === 'checking' ? 'Prüfe …' : '—'}
              </strong>
            </div>
            {release?.latest && ghPhase !== 'checking' && (
              <Badge tone={release.newer ? 'warning' : 'accent'} dot>
                {release.newer ? 'Update verfügbar' : 'Aktuell'}
              </Badge>
            )}
          </div>

          {(ghPhase === 'starting' || ghPhase === 'installing') && (
            <div className="ota-progress">
              <div className="slider-head">
                <span className="field-label">
                  {ghPhase === 'starting' ? 'Update wird vorbereitet …' : release?.latest ? `Lade ${release.latest} und schreibe Firmware …` : 'Update läuft …'}
                </span>
                <span className="slider-value">Bitte warten</span>
              </div>
              <ProgressBar value={100} tone="accent" />
            </div>
          )}

          {ghError && (
            <Callout tone={ghPhase === 'error' ? 'danger' : 'warning'} title="GitHub-Update nicht möglich">
              {ghError}
            </Callout>
          )}
          {ghPhase === 'done' && (
            <Callout tone="success" title="Update abgeschlossen">
              Das AMS-C läuft jetzt mit v{m.version}. Deine Einstellungen bleiben erhalten.
            </Callout>
          )}
        </div>

        <div className="hero-actions">
          <Button
            icon={<CloudDownload size={16} />}
            onClick={() => void installFromGithub()}
            loading={busy}
            disabled={busy || !hasUpdate || ghPhase === 'checking'}
          >
            {busy
              ? 'Update läuft …'
              : hasUpdate
                ? `Version ${release?.latest} installieren`
                : ghPhase === 'checking'
                  ? 'Prüfe Release …'
                  : 'Kein Update verfügbar'}
          </Button>
          <span className="muted small">Erfordert eine aktive WLAN-Verbindung. Ein Downgrade ist nicht vorgesehen.</span>
        </div>

        <div className="callout callout-info">
          <span className="callout-icon"><Wifi size={16} /></span>
          <div className="callout-body">
            <div className="callout-text">
              Die Firmware wird von GitHub (<code>{m.repo}</code>) geladen, auf dem Gerät geprüft und in die OTA-Partition geschrieben. Nach erfolgreichem Update startet das AMS-C automatisch neu.
            </div>
          </div>
        </div>
      </Card>

      <Card
        eyebrow="LOKALE FIRMWARE"
        title="Firmware-Datei hochladen"
        subtitle="Spielt eine gebaute BambuTagger-AMS.bin direkt über WLAN ein – ohne GitHub und ohne USB-Kabel."
        action={upPhase === 'done' ? <Badge tone="accent" dot>Aktualisiert</Badge> : undefined}
      >
        <div className="ota-file-row">
          <input
            className="ota-file-input"
            type="file"
            accept=".bin,application/octet-stream"
            disabled={busy}
            onChange={(e) => {
              setUpFile(e.target.files?.[0] ?? null);
              setUpError(null);
              setUpDoneSize(null);
              if (upPhase === 'done' || upPhase === 'error') {
                setUpPhase('idle');
                setUpPct(0);
              }
            }}
          />
          <Button
            icon={<FileUp size={16} />}
            onClick={() => void installFromFile()}
            loading={busyUp}
            disabled={busy || !upFile}
          >
            {busyUp ? (upPhase === 'uploading' ? `Upload läuft … ${upPct}%` : 'Update läuft …') : 'Firmware hochladen'}
          </Button>
        </div>
        {(upPhase === 'uploading' || upPhase === 'installing') && (
          <div className="ota-progress">
            <div className="slider-head">
              <span className="field-label">
                {upPhase === 'uploading'
                  ? `Firmware wird übertragen … ${upPct}%`
                  : 'Firmware wird geschrieben, AMS-C startet neu …'}
              </span>
              <span className="slider-value">{upPct}%</span>
            </div>
            <ProgressBar value={upPct} tone="accent" />
          </div>
        )}
        {upError && (
          <Callout tone="danger" title="Update fehlgeschlagen">{upError}</Callout>
        )}
        {upPhase === 'done' && (
          <Callout tone="success" title="Update abgeschlossen">
            Die Firmware{upDoneSize ? ` (${formatBytes(upDoneSize)})` : ''} wurde geschrieben und das AMS-C ist neu gestartet. Einstellungen bleiben erhalten.
          </Callout>
        )}
        <div className="callout callout-info">
          <span className="callout-icon"><FileUp size={16} /></span>
          <div className="callout-body">
            <div className="callout-text">
              Die Datei wird per <code>POST /api/ota/upload</code> an das AMS-C übertragen und in die freie OTA-Partition geschrieben. Der Fortschritt erscheint auch auf dem TFT.
            </div>
          </div>
        </div>
      </Card>

      <Card eyebrow="NEUSTART" title="Gerät neu starten" subtitle="Beendet WLAN-, MQTT- und RFID-Verbindungen und startet das AMS-C neu. Einstellungen bleiben erhalten.">
        <div className="danger-actions">
          <Button variant="outline" icon={<RotateCcw size={16} />} onClick={() => setRebootOpen(true)}>
            Neustart
          </Button>
          <Button variant="danger-ghost" icon={<ShieldAlert size={16} />} onClick={() => setResetOpen(true)}>
            Werkseinstellungen
          </Button>
        </div>
        <p className="field-hint">
          Ein Werksreset löscht WLAN-Zugang, Druckerdaten, Gerätename und LED-Helligkeit. Danach startet das AMS-C im Hotspot-Modus mit dem Standardnamen <code>BambuTagger-AMS</code>.
        </p>
      </Card>

      <Modal
        open={rebootOpen}
        title="AMS-C neu starten?"
        onClose={() => setRebootOpen(false)}
        footer={
          <>
            <Button variant="ghost" onClick={() => setRebootOpen(false)}>
              Abbrechen
            </Button>
            <Button
              icon={<RotateCcw size={16} />}
              onClick={() => {
                setRebootOpen(false);
                void k.reboot();
              }}
            >
              Jetzt neu starten
            </Button>
          </>
        }
      >
        <p>Das Gerät ist für einige Sekunden nicht erreichbar. Die Web-Oberfläche verbindet sich danach automatisch wieder.</p>
      </Modal>

      <Modal
        open={resetOpen}
        title="Auf Werkseinstellungen zurücksetzen?"
        onClose={() => {
          setResetOpen(false);
          setResetText('');
        }}
        footer={
          <>
            <Button
              variant="ghost"
              onClick={() => {
                setResetOpen(false);
                setResetText('');
              }}
            >
              Abbrechen
            </Button>
            <Button variant="danger" icon={<ShieldAlert size={16} />} disabled={resetText.trim().toUpperCase() !== 'RESET'} loading={resetting} onClick={() => void doReset()}>
              Alles löschen &amp; zurücksetzen
            </Button>
          </>
        }
      >
        <p>
          Dabei werden <strong>WLAN-Zugang, Drucker- und MQTT-Einstellungen, Gerätename sowie die LED-Helligkeit</strong> unwiderruflich gelöscht. Das AMS-C startet anschließend im Hotspot-Modus.
        </p>
        <TextField
          label="Zur Bestätigung RESET eingeben"
          placeholder="RESET"
          value={resetText}
          onChange={(e) => setResetText(e.target.value)}
          autoComplete="off"
          spellCheck={false}
        />
      </Modal>
    </>
  );
}
