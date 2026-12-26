import { Radar } from 'lucide-react';
import type { DragEvent } from 'react';

import { moduleNodeId } from '../domain/draft';
import { useStore } from '../state/store';
import { FILTER_DRAG_TYPE } from './Canvas';
import { describeValueType } from '../domain/draft';
import { useModules } from './hooks';
import { filterTypeHint, filterTypeLabel, moduleLabel, moduleTypeLabel, valueTypeClass } from './labels';
import { filterIcon, moduleIcon } from './nodes';

function FilterPalette() {
  const filterTypes = useStore((s) => s.filterTypes);
  const busy = useStore((s) => s.busy);

  const onDragStart = (event: DragEvent, type: string) => {
    event.dataTransfer.setData(FILTER_DRAG_TYPE, type);
    event.dataTransfer.effectAllowed = 'copy';
  };

  return (
    <section className="sidebar-section">
      <h2>Filters</h2>
      <p className="hint">Drag one onto the canvas, then wire its pins to modules.</p>
      <div className="palette">
        {filterTypes.map((type) => {
          const Icon = filterIcon(type.type);
          const wireable = type.inputs.length + type.outputs.length > 0;
          const valueTypes = [...new Set([...type.inputs, ...type.outputs].map((p) => p.valueType))];
          return (
            <div
              key={type.type}
              className={`palette-item ft-${type.type}${wireable ? '' : ' disabled'}`}
              draggable={wireable && !busy}
              onDragStart={(event) => onDragStart(event, type.type)}
              title={filterTypeHint(type.type)}
            >
              <span className="node-icon"><Icon size={15} /></span>
              <span className="palette-text">
                <span className="palette-name">{filterTypeLabel(type.type)}</span>
                <span className="palette-meta">
                  {wireable ? `${type.inputs.length} in · ${type.outputs.length} out` : 'no pins yet'}
                </span>
              </span>
              <span className="palette-types">
                {valueTypes.map((vt) => (
                  <span key={vt} className={`type-dot ${valueTypeClass(vt)}`} title={describeValueType(vt)} />
                ))}
              </span>
            </div>
          );
        })}
      </div>
    </section>
  );
}

function ModuleList() {
  const modules = useModules();
  const draft = useStore((s) => s.draft);
  const busy = useStore((s) => s.busy);
  const detectModules = useStore((s) => s.detectModules);
  const select = useStore((s) => s.select);

  return (
    <section className="sidebar-section">
      <div className="section-title-row">
        <h2>Modules</h2>
        <span className="count">{modules.length}</span>
      </div>
      <button className="button primary block" onClick={detectModules} disabled={!!busy}>
        <Radar size={15} className={busy === 'Scanning the bus' ? 'spin' : undefined} />
        {busy === 'Scanning the bus' ? 'Scanning the bus…' : 'Detect modules'}
      </button>
      <ul className="module-list">
        {modules.map((module) => {
          const Icon = moduleIcon(module.type);
          const wired = draft.filter((f) => f.connections.some((m) => m.address === module.address)).length;
          return (
            <li key={module.address}>
              <button className="module-item" onClick={() => select(moduleNodeId(module.address))} title={module.name ? `${module.name} (${moduleTypeLabel(module.type)})` : undefined}>
                <span className="node-icon"><Icon size={14} /></span>
                <span className="module-text">
                  <span className="module-name">{moduleLabel(module)}</span>
                  <span className="module-meta">{wired > 0 ? `${wired} filter${wired === 1 ? '' : 's'}` : 'unused'}</span>
                </span>
                <span className="address-badge">A{module.address}</span>
              </button>
            </li>
          );
        })}
        {modules.length === 0 && <li className="hint">No modules yet. Detect them to scan the bus.</li>}
      </ul>
    </section>
  );
}

function Legend() {
  return (
    <section className="sidebar-section legend">
      <h2>Wires</h2>
      <div className="legend-row"><span className="type-dot vt-digital" /> On/off</div>
      <div className="legend-row"><span className="type-dot vt-dimmer" /> Dimmer level</div>
      <div className="legend-row"><span className="type-dot vt-temperature" /> Temperature</div>
      <div className="legend-row"><span className="legend-dash" /> Not applied yet</div>
    </section>
  );
}

export function Sidebar() {
  return (
    <aside className="sidebar">
      <FilterPalette />
      <ModuleList />
      <Legend />
    </aside>
  );
}
