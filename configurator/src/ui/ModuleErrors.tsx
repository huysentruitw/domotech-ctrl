import { RefreshCw } from 'lucide-react';

import type { DeviceClient } from '../api/device';
import { errorsPer100Scans, formatErrorRate, modulesWithErrors } from '../domain/moduleErrors';
import { useDeviceData, useModules } from './hooks';
import { moduleLabel } from './labels';

const REFRESH_MS = 60_000;

const formatCount = (count: number) => count.toLocaleString('en-US');

const loadModuleScans = (client: DeviceClient) => client.getModuleScans();

export function ModuleErrors() {
  const modules = useModules();
  const { data: scans, error, loading, refresh } = useDeviceData(loadModuleScans, REFRESH_MS);

  if (!scans && !error) return null; // Still loading, or the firmware does not have it yet

  const labelOf = (address: number) => {
    const module = modules.find((m) => m.address === address);
    return module ? moduleLabel(module) : 'Unknown module';
  };
  const rows = modulesWithErrors(scans ?? []);

  return (
    <section className="panel-section">
      <div className="section-title-row">
        <h2>Errors per module</h2>
        <button className="icon-button" onClick={() => void refresh()} title="Refresh">
          <RefreshCw size={14} className={loading ? 'spin' : undefined} />
        </button>
      </div>
      {error && <p className="error-text">{error}</p>}
      {scans && rows.length === 0 && <p className="hint">No errors in the last 24 hours.</p>}
      {rows.length > 0 && (
        <>
          <table className="module-errors">
            <thead>
              <tr>
                <th>Module</th>
                <th>Scans</th>
                <th>Retries</th>
                <th>No answer</th>
                <th>Errors per 100 scans</th>
              </tr>
            </thead>
            <tbody>
              {rows.map((row) => (
                <tr key={row.address}>
                  <td>{labelOf(row.address)} <span className="muted">A{row.address}</span></td>
                  <td>{formatCount(row.scans)}</td>
                  <td>{formatCount(row.retries)}</td>
                  <td>{formatCount(row.failures)}</td>
                  <td>{formatErrorRate(errorsPer100Scans(row))}</td>
                </tr>
              ))}
            </tbody>
          </table>
          <p className="hint">
            The worst first, for at most 24 hours since the controller started. Modules without errors are not listed. Errors at one module point to its own connector, errors at several modules to a cable they share.
          </p>
        </>
      )}
    </section>
  );
}
