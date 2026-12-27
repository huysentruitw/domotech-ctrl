import { Activity, Clock, Cpu, LockOpen, MemoryStick, Monitor, Moon, Printer, RefreshCw, Router, Sun, Wifi, WifiOff } from 'lucide-react';
import { useEffect, useState } from 'react';

import { useStore, type Theme } from '../state/store';
import { formatBytes } from './labels';

export const INFO_REFRESH_MS = 30_000;

function SignalBars({ quality }: { quality: number | undefined }) {
  const bars = quality === undefined ? 0 : Math.max(1, Math.ceil(quality / 25));
  return (
    <span className="signal-bars" aria-label={`Signal ${quality ?? '?'}%`}>
      {[1, 2, 3, 4].map((bar) => <span key={bar} className={bar <= bars ? 'on' : ''} style={{ height: 3 + bar * 3 }} />)}
    </span>
  );
}

function RefreshRing({ since }: { since: number | undefined }) {
  const [now, setNow] = useState(Date.now());
  useEffect(() => {
    const timer = setInterval(() => setNow(Date.now()), 1000);
    return () => clearInterval(timer);
  }, []);

  const fraction = since ? Math.min(1, (now - since) / INFO_REFRESH_MS) : 0;
  const circumference = 2 * Math.PI * 7;
  return (
    <svg className="refresh-ring" width="18" height="18" viewBox="0 0 18 18" aria-hidden>
      <circle cx="9" cy="9" r="7" className="ring-track" />
      <circle cx="9" cy="9" r="7" className="ring-fill" strokeDasharray={circumference} strokeDashoffset={circumference * (1 - fraction)} />
    </svg>
  );
}

function DeviceStatus() {
  const info = useStore((s) => s.info);
  const infoAt = useStore((s) => s.infoAt);
  const online = useStore((s) => s.online);
  const refreshInfo = useStore((s) => s.refreshInfo);
  const changePassword = useStore((s) => s.changePassword);

  return (
    <div className="device-status">
      <span className={`status-pill ${online === null ? 'unknown' : online ? 'online' : 'offline'}`}>
        <span className="status-dot" />
        {online === null ? 'Connecting' : online ? 'Online' : 'Offline'}
      </span>
      {info && (
        <>
          <span className="stat" title="Firmware version"><Cpu size={14} /> {info.version ?? '?'}</span>
          <span className="stat" title={info.rssi !== undefined ? `RSSI ${info.rssi} dBm` : 'Wi-Fi'}>
            {info.quality !== undefined ? <Wifi size={14} /> : <WifiOff size={14} />}
            <SignalBars quality={info.quality} />
            {info.quality !== undefined ? `${info.quality}%` : '–'}
          </span>
          <span className={`stat ${info.mqttConnected ? 'good' : 'bad'}`} title={`MQTT: ${info.mqtt ?? 'unknown'}`}>
            <Activity size={14} /> MQTT {info.mqttConnected ? 'up' : 'down'}
          </span>
          <span className="stat" title="Free internal RAM"><MemoryStick size={14} /> {formatBytes(info.freeMemory)}</span>
          <span className="stat wide" title="Controller clock"><Clock size={14} /> {info.time?.split(' ')[1] ?? '–'}</span>
          {info.passwordSet === false && (
            <button className="stat bad stat-action" onClick={() => void changePassword()} title="Anyone on the network can change this controller: set a password">
              <LockOpen size={14} /> No password
            </button>
          )}
        </>
      )}
      <button className="icon-button" onClick={() => void refreshInfo()} title="Refresh now (every 30 s automatically)">
        <RefreshRing since={infoAt} />
      </button>
    </div>
  );
}

function HostField() {
  const host = useStore((s) => s.host);
  const setHost = useStore((s) => s.setHost);
  const load = useStore((s) => s.load);
  const connection = useStore((s) => s.connection);
  const [value, setValue] = useState(host);
  useEffect(() => setValue(host), [host]);

  return (
    <form
      className="host-field"
      onSubmit={(event) => {
        event.preventDefault();
        if (value.trim() === host) void load();
        else setHost(value);
      }}
    >
      <Router size={15} />
      <input value={value} onChange={(event) => setValue(event.target.value)} spellCheck={false} aria-label="Controller address" />
      <button className="icon-button" type="submit" title="Reload the configuration from the controller">
        <RefreshCw size={14} className={connection === 'loading' ? 'spin' : undefined} />
      </button>
    </form>
  );
}

const nextTheme: Record<Theme, Theme> = { system: 'light', light: 'dark', dark: 'system' };

export function TopBar() {
  const theme = useStore((s) => s.theme);
  const setTheme = useStore((s) => s.setTheme);
  const setDevicePanelOpen = useStore((s) => s.setDevicePanelOpen);
  const setLabelsOpen = useStore((s) => s.setLabelsOpen);
  const ready = useStore((s) => s.connection === 'ready');
  const ThemeIcon = theme === 'light' ? Sun : theme === 'dark' ? Moon : Monitor;

  return (
    <header className="top-bar">
      <div className="brand">
        <span className="brand-mark">D</span>
        <span className="brand-text">Domotech <b>Configurator</b></span>
      </div>
      <HostField />
      <DeviceStatus />
      <div className="top-actions">
        <button className="button ghost" onClick={() => setLabelsOpen(true)} disabled={!ready} title="Print labels for the push buttons">
          <Printer size={15} /> Labels
        </button>
        <button className="button ghost" onClick={() => setDevicePanelOpen(true)}>
          <Cpu size={15} /> Device
        </button>
        <button className="icon-button" onClick={() => setTheme(nextTheme[theme])} title={`Theme: ${theme}`}>
          <ThemeIcon size={16} />
        </button>
      </div>
    </header>
  );
}
