import { ReactFlowProvider } from '@xyflow/react';
import { KeyRound, Lock, Plug, RefreshCw } from 'lucide-react';
import { useEffect } from 'react';

import { isTauri } from './api/transport';
import { useStore } from './state/store';
import { Canvas } from './ui/Canvas';
import { ChangesBar } from './ui/ChangesBar';
import { DevicePanel } from './ui/DevicePanel';
import { Inspector } from './ui/Inspector';
import { LabelsDialog } from './ui/LabelsDialog';
import { ConfirmDialog, PasswordDialog, Toasts } from './ui/Overlays';
import { Sidebar } from './ui/Sidebar';
import { INFO_REFRESH_MS, TopBar } from './ui/TopBar';

function useTheme() {
  const theme = useStore((s) => s.theme);
  useEffect(() => {
    const root = document.documentElement;
    if (theme === 'system') delete root.dataset.theme;
    else root.dataset.theme = theme;
  }, [theme]);
}

function useInfoPolling() {
  const host = useStore((s) => s.host);
  const refreshInfo = useStore((s) => s.refreshInfo);
  useEffect(() => {
    const timer = setInterval(() => void refreshInfo(), INFO_REFRESH_MS);
    return () => clearInterval(timer);
  }, [host, refreshInfo]);
}

function ConnectionState() {
  const connection = useStore((s) => s.connection);
  const loadError = useStore((s) => s.loadError);
  const host = useStore((s) => s.host);
  const hasNodes = useStore((s) => s.nodes.length > 0);
  const load = useStore((s) => s.load);
  const unlock = useStore((s) => s.unlock);

  if (connection === 'locked') {
    return (
      <div className="canvas-overlay">
        <div className="empty-card">
          <Lock size={28} />
          <h2>The controller is protected by a password</h2>
          <p>Enter it to read and change the configuration of {host}.</p>
          <button className="button primary" onClick={() => void unlock()}>
            <KeyRound size={15} /> Enter password
          </button>
        </div>
      </div>
    );
  }

  if (connection === 'error') {
    return (
      <div className="canvas-overlay">
        <div className="empty-card">
          <Plug size={28} />
          <h2>Can't reach the controller</h2>
          <p>{loadError}</p>
          {!isTauri() && <p className="hint">In the browser, requests go through the Vite dev server (<code>npm run dev</code>), which forwards them to {host}.</p>}
          <button className="button primary" onClick={() => void load()}>
            <RefreshCw size={15} /> Try again
          </button>
        </div>
      </div>
    );
  }

  if (connection === 'loading' && !hasNodes) {
    return (
      <div className="canvas-overlay">
        <div className="empty-card"><span className="spinner large" /><p>Reading the configuration from {host}…</p></div>
      </div>
    );
  }

  if (connection === 'ready' && !hasNodes) {
    return (
      <div className="canvas-overlay passthrough">
        <div className="empty-card">
          <h2>Nothing configured yet</h2>
          <p>Detect the modules on the bus to get started.</p>
        </div>
      </div>
    );
  }

  return null;
}

export function App() {
  const load = useStore((s) => s.load);
  useTheme();
  useInfoPolling();

  useEffect(() => {
    void load();
  }, [load]);

  return (
    <ReactFlowProvider>
      <div className="app">
        <TopBar />
        <main className="workspace">
          <Sidebar />
          <div className="canvas-area">
            <Canvas />
            <ConnectionState />
            <ChangesBar />
          </div>
          <Inspector />
        </main>
        <DevicePanel />
        <LabelsDialog />
        <ConfirmDialog />
        <PasswordDialog />
        <Toasts />
      </div>
    </ReactFlowProvider>
  );
}
