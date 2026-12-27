import { Download, FileText, KeyRound, RefreshCw, RotateCcw, Trash2, Upload, X } from 'lucide-react';
import { useCallback, useEffect, useRef, useState, type ChangeEvent } from 'react';

import { DeviceClient } from '../api/device';
import { backupFileName } from '../domain/backup';
import { useStore } from '../state/store';

function useDeviceText(load: (client: DeviceClient) => Promise<string>, autoRefreshMs?: number) {
  const host = useStore((s) => s.host);
  const password = useStore((s) => s.password);
  const [text, setText] = useState<string>('');
  const [error, setError] = useState<string | null>(null);
  const [loading, setLoading] = useState(false);

  const refresh = useCallback(async () => {
    setLoading(true);
    try {
      setText(await load(new DeviceClient(host, password)));
      setError(null);
    } catch (e) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setLoading(false);
    }
  }, [host, password, load]);

  useEffect(() => {
    void refresh();
    if (!autoRefreshMs) return;
    const timer = setInterval(() => void refresh(), autoRefreshMs);
    return () => clearInterval(timer);
  }, [refresh, autoRefreshMs]);

  return { text, error, loading, refresh };
}

const loadDiagnostics = (client: DeviceClient) => client.getDiagnostics();

function Diagnostics() {
  const [auto, setAuto] = useState(false);
  const { text, error, loading, refresh } = useDeviceText(loadDiagnostics, auto ? 5_000 : undefined);

  return (
    <section className="panel-section">
      <div className="section-title-row">
        <h2>Diagnostics</h2>
        <label className="toggle">
          <input type="checkbox" checked={auto} onChange={(event) => setAuto(event.target.checked)} /> every 5 s
        </label>
        <button className="icon-button" onClick={() => void refresh()} title="Refresh">
          <RefreshCw size={14} className={loading ? 'spin' : undefined} />
        </button>
      </div>
      {error ? <p className="error-text">{error}</p> : <pre className="raw">{text || '…'}</pre>}
    </section>
  );
}

function Info() {
  const info = useStore((s) => s.info);
  return (
    <section className="panel-section">
      <h2>Info</h2>
      <pre className="raw">{info?.raw ?? '…'}</pre>
    </section>
  );
}

function Files() {
  const host = useStore((s) => s.host);
  const password = useStore((s) => s.password);
  const [files, setFiles] = useState<string[]>([]);
  const [open, setOpen] = useState<string | null>(null);
  const [content, setContent] = useState('');
  const [error, setError] = useState<string | null>(null);

  const refresh = useCallback(async () => {
    try {
      setFiles(await new DeviceClient(host, password).listFiles());
      setError(null);
    } catch (e) {
      setError(e instanceof Error ? e.message : String(e));
    }
  }, [host, password]);

  useEffect(() => void refresh(), [refresh]);

  const show = async (name: string) => {
    if (open === name) {
      setOpen(null);
      return;
    }
    setOpen(name);
    setContent('…');
    try {
      setContent((await new DeviceClient(host, password).getFile(name)) || '(empty)');
    } catch (e) {
      setContent(e instanceof Error ? e.message : String(e));
    }
  };

  return (
    <section className="panel-section">
      <div className="section-title-row">
        <h2>Files</h2>
        <button className="icon-button" onClick={() => void refresh()} title="Refresh">
          <RefreshCw size={14} />
        </button>
      </div>
      {error && <p className="error-text">{error}</p>}
      <ul className="file-list">
        {files.map((name) => (
          <li key={name}>
            <button className={`file-item${open === name ? ' open' : ''}`} onClick={() => void show(name)}>
              <FileText size={14} /> {name}
            </button>
            {open === name && <pre className="raw">{content}</pre>}
          </li>
        ))}
        {files.length === 0 && !error && <li className="hint">No files.</li>}
      </ul>
    </section>
  );
}

const DOWNLOAD_URL_LIFETIME_MS = 60_000;

function saveFile(name: string, text: string) {
  const url = URL.createObjectURL(new Blob([text], { type: 'application/json' }));
  const link = document.createElement('a');
  link.href = url;
  link.download = name;
  link.click();
  setTimeout(() => URL.revokeObjectURL(url), DOWNLOAD_URL_LIFETIME_MS);
}

function Backup() {
  const host = useStore((s) => s.host);
  const busy = useStore((s) => s.busy);
  const ready = useStore((s) => s.connection === 'ready');
  const exportBackup = useStore((s) => s.exportBackup);
  const importBackup = useStore((s) => s.importBackup);
  const setOpen = useStore((s) => s.setDevicePanelOpen);
  const fileInput = useRef<HTMLInputElement>(null);

  const restore = async (file: File | undefined) => {
    if (!file) return;
    const text = await file.text();
    setOpen(false);
    await importBackup(text);
  };

  return (
    <section className="panel-section">
      <h2>Backup</h2>
      <p className="hint">
        Saves the names, module settings, learned IR codes and filters the controller has, with their place on the canvas. Restoring a backup turns it into unapplied changes, to review before you Apply.
      </p>
      <div className="backup-actions">
        <button className="button" onClick={() => saveFile(backupFileName(host, new Date()), exportBackup())} disabled={!ready || !!busy}>
          <Download size={15} /> Save backup
        </button>
        <button className="button" onClick={() => fileInput.current?.click()} disabled={!ready || !!busy}>
          <Upload size={15} /> Restore…
        </button>
        <input
          ref={fileInput}
          type="file"
          accept=".json,application/json"
          hidden
          onChange={(event) => {
            void restore(event.target.files?.[0]);
            event.target.value = '';
          }}
        />
      </div>
    </section>
  );
}

function Password() {
  const busy = useStore((s) => s.busy);
  const passwordSet = useStore((s) => s.info?.passwordSet);
  const changePassword = useStore((s) => s.changePassword);

  return (
    <section className="panel-section">
      <h2>Password</h2>
      <div className="danger-row">
        <div>
          <b>{passwordSet ? 'Protected by a password' : 'No password'}</b>
          <p className={passwordSet ? 'hint' : 'error-text'}>
            {passwordSet
              ? 'Every request but the status needs it. A factory reset clears it.'
              : 'Anyone on the network can change or reset this controller, and the first to set a password claims it.'}
          </p>
        </div>
        <button className="button" onClick={() => void changePassword()} disabled={!!busy || passwordSet === undefined}>
          <KeyRound size={15} /> {passwordSet ? 'Change' : 'Set'}
        </button>
      </div>
    </section>
  );
}

const firmwarePhaseText = {
  uploading: 'Uploading the new firmware…',
  restarting: 'Waiting for the controller to restart…',
};

function Firmware() {
  const busy = useStore((s) => s.busy);
  const info = useStore((s) => s.info);
  const phase = useStore((s) => s.firmwareUpdate);
  const updateFirmware = useStore((s) => s.updateFirmware);
  const fileInput = useRef<HTMLInputElement>(null);

  const onFilePicked = (event: ChangeEvent<HTMLInputElement>) => {
    const file = event.target.files?.[0];
    event.target.value = '';
    if (file) void updateFirmware(file);
  };

  return (
    <section className="panel-section">
      <h2>Firmware</h2>
      <div className="danger-row">
        <div>
          <b>Version {info?.version ?? '…'}</b>
          <p className="hint">
            {phase
              ? firmwarePhaseText[phase]
              : `Running from partition ${info?.partition ?? '?'}. Pick a firmware.bin to update it over the network; the controller restarts.`}
          </p>
        </div>
        <input ref={fileInput} type="file" accept=".bin" hidden onChange={onFilePicked} />
        <button className="button" onClick={() => fileInput.current?.click()} disabled={!!busy}>
          {phase ? <RefreshCw size={15} className="spin" /> : <Upload size={15} />} {phase ? 'Updating' : 'Update'}
        </button>
      </div>
    </section>
  );
}

function DangerZone() {
  const busy = useStore((s) => s.busy);
  const forgetEverything = useStore((s) => s.forgetEverything);
  const factoryReset = useStore((s) => s.factoryReset);

  return (
    <section className="panel-section danger-zone">
      <h2>Danger zone</h2>
      <div className="danger-row">
        <div>
          <b>Forget everything</b>
          <p className="hint">Removes all modules and filters. Wi-Fi and MQTT settings stay.</p>
        </div>
        <button className="button danger" onClick={() => void forgetEverything()} disabled={!!busy}>
          <Trash2 size={15} /> Forget
        </button>
      </div>
      <div className="danger-row">
        <div>
          <b>Factory reset</b>
          <p className="hint">Clears the Wi-Fi and MQTT credentials and the password. The controller starts in setup mode after a reboot.</p>
        </div>
        <button className="button danger" onClick={() => void factoryReset()} disabled={!!busy}>
          <RotateCcw size={15} /> Reset
        </button>
      </div>
    </section>
  );
}

export function DevicePanel() {
  const open = useStore((s) => s.devicePanelOpen);
  const setOpen = useStore((s) => s.setDevicePanelOpen);
  const host = useStore((s) => s.host);

  useEffect(() => {
    if (!open) return;
    const onKeyDown = (event: KeyboardEvent) => event.key === 'Escape' && setOpen(false);
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [open, setOpen]);

  if (!open) return null;

  return (
    <div className="drawer-backdrop" onClick={() => setOpen(false)}>
      <div className="drawer" onClick={(event) => event.stopPropagation()} role="dialog" aria-label="Device">
        <header className="drawer-header">
          <h1>Controller <span className="muted">{host}</span></h1>
          <button className="icon-button" onClick={() => setOpen(false)} title="Close">
            <X size={16} />
          </button>
        </header>
        <div className="drawer-body">
          <Info />
          <Diagnostics />
          <Files />
          <Backup />
          <Password />
          <Firmware />
          <DangerZone />
        </div>
      </div>
    </div>
  );
}
