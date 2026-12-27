import { Radar, Search, X } from 'lucide-react';
import { useEffect, useMemo, useRef, useState, type DragEvent, type KeyboardEvent as ReactKeyboardEvent, type ReactNode } from 'react';

import type { ModuleInfo } from '../api/model';
import { filterNodeId, moduleNodeId, type DraftFilter } from '../domain/draft';
import { groupByType, search, type SearchEntry } from '../domain/overview';
import { useStore } from '../state/store';
import { FILTER_DRAG_TYPE } from './Canvas';
import { useJumpTo, useModules, useSelectedNodeIds } from './hooks';
import { filterTypeHint, filterTypeLabel, moduleLabel, moduleTypeLabel } from './labels';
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
      <h2>Add a filter</h2>
      <p className="hint">Drag one onto the canvas, then wire its pins to modules.</p>
      <div className="palette">
        {filterTypes.map((type) => {
          const Icon = filterIcon(type.type);
          const wireable = type.inputs.length + type.outputs.length > 0;
          return (
            <div
              key={type.type}
              className={`palette-item ft-${type.type}${wireable ? '' : ' disabled'}`}
              draggable={wireable && !busy}
              onDragStart={(event) => onDragStart(event, type.type)}
              title={wireable ? filterTypeHint(type.type) : 'No pins yet'}
            >
              <Icon size={13} /> {filterTypeLabel(type.type)}
            </div>
          );
        })}
      </div>
    </section>
  );
}

function FilterItemContent({ filter, meta }: { filter: DraftFilter; meta?: string }) {
  const Icon = filterIcon(filter.type);
  return (
    <>
      <span className={`node-icon ft-${filter.type}`}><Icon size={14} /></span>
      <span className="module-text">
        <span className="module-name">{filter.name}</span>
        {meta && <span className="module-meta">{meta}</span>}
      </span>
    </>
  );
}

function ModuleItemContent({ module, meta }: { module: ModuleInfo; meta: string }) {
  const Icon = moduleIcon(module.type);
  return (
    <>
      <span className="node-icon"><Icon size={14} /></span>
      <span className="module-text">
        <span className="module-name">{moduleLabel(module)}</span>
        <span className="module-meta">{[module.name && moduleTypeLabel(module.type), meta].filter(Boolean).join(' · ')}</span>
      </span>
      <span className="address-badge">A{module.address}</span>
    </>
  );
}

function JumpItem({ nodeId, title, children }: { nodeId: string; title: string; children: ReactNode }) {
  const jumpTo = useJumpTo();
  const isSelected = useSelectedNodeIds().includes(nodeId);
  return (
    <li>
      <button className={`module-item${isSelected ? ' selected' : ''}`} onClick={() => jumpTo(nodeId)} title={title}>
        {children}
      </button>
    </li>
  );
}

function FilterList() {
  const draft = useStore((s) => s.draft);
  const filterTypes = useStore((s) => s.filterTypes);
  const groups = useMemo(() => groupByType(draft, filterTypes.map((t) => t.type)), [draft, filterTypes]);

  if (groups.length === 0) return <p className="hint">No filters yet. Drag one onto the canvas.</p>;

  return groups.map(({ type, filters }) => (
    <details key={type} className="filter-group" open>
      <summary>{filterTypeLabel(type)} <span className="count">{filters.length}</span></summary>
      <ul className="module-list">
        {filters.map((filter) => (
          <JumpItem key={filter.key} nodeId={filterNodeId(filter.key)} title={filter.name}>
            <FilterItemContent filter={filter} />
          </JumpItem>
        ))}
      </ul>
    </details>
  ));
}

function ModuleList() {
  const modules = useModules();
  const draft = useStore((s) => s.draft);
  const busy = useStore((s) => s.busy);
  const detectModules = useStore((s) => s.detectModules);

  return (
    <>
      <button className="button primary block" onClick={detectModules} disabled={!!busy}>
        <Radar size={15} className={busy === 'Scanning the bus' ? 'spin' : undefined} />
        {busy === 'Scanning the bus' ? 'Scanning the bus…' : 'Detect modules'}
      </button>
      <ul className="module-list">
        {modules.map((module) => {
          const wired = draft.filter((f) => f.connections.some((m) => m.address === module.address)).length;
          return (
            <JumpItem key={module.address} nodeId={moduleNodeId(module.address)} title={`${moduleLabel(module)} (${moduleTypeLabel(module.type)})`}>
              <ModuleItemContent module={module} meta={wired > 0 ? `${wired} filter${wired === 1 ? '' : 's'}` : 'unused'} />
            </JumpItem>
          );
        })}
        {modules.length === 0 && <li className="hint">No modules yet. Detect them to scan the bus.</li>}
      </ul>
    </>
  );
}

type Tab = 'filters' | 'modules';

function Lists() {
  const filterCount = useStore((s) => s.draft.length);
  const moduleCount = useStore((s) => s.modules.length);
  const [chosen, setChosen] = useState<Tab | null>(null);
  const tab = chosen ?? (filterCount > 0 ? 'filters' : 'modules'); // Without filters, detecting modules comes first

  const tabButton = (id: Tab, label: string, count: number) => (
    <button role="tab" aria-selected={tab === id} className={tab === id ? 'active' : undefined} onClick={() => setChosen(id)}>
      {label} <span className="count">{count}</span>
    </button>
  );

  return (
    <section className="sidebar-section">
      <div className="tabs" role="tablist">
        {tabButton('filters', 'Filters', filterCount)}
        {tabButton('modules', 'Modules', moduleCount)}
      </div>
      {tab === 'filters' ? <FilterList /> : <ModuleList />}
    </section>
  );
}

function useSearch(query: string) {
  const modules = useModules();
  const draft = useStore((s) => s.draft);

  const entries = useMemo<SearchEntry[]>(
    () => [
      ...draft.map((filter) => ({ nodeId: filterNodeId(filter.key), name: filter.name, keywords: [filterTypeLabel(filter.type)], pinNames: [] })),
      ...modules.map((module) => ({
        nodeId: moduleNodeId(module.address),
        name: moduleLabel(module),
        keywords: [moduleTypeLabel(module.type), `A${module.address}`],
        pinNames: [...module.inputs, ...module.outputs].map((pin) => pin.name).filter(Boolean),
      })),
    ],
    [draft, modules],
  );

  return useMemo(
    () =>
      search(entries, query).map((match) => ({
        ...match,
        filter: draft.find((f) => filterNodeId(f.key) === match.nodeId),
        module: modules.find((m) => moduleNodeId(m.address) === match.nodeId),
      })),
    [entries, query, draft, modules],
  );
}

const resultId = (index: number): string => `search-result-${index}`;

function useSearchShortcut(focus: () => void) {
  useEffect(() => {
    const onKeyDown = (event: KeyboardEvent) => {
      if (!(event.ctrlKey || event.metaKey) || event.key.toLowerCase() !== 'k') return;
      event.preventDefault();
      const { confirmRequest, passwordRequest, devicePanelOpen, labelsOpen } = useStore.getState();
      if (!confirmRequest && !passwordRequest && !devicePanelOpen && !labelsOpen) focus();
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [focus]);
}

export function Sidebar() {
  const [query, setQuery] = useState('');
  const [active, setActive] = useState(0);
  const input = useRef<HTMLInputElement>(null);
  const jumpTo = useJumpTo();
  const results = useSearch(query);
  const searching = query.trim() !== '';
  const current = Math.min(active, results.length - 1); // Results can disappear while searching

  useSearchShortcut(useMemo(() => () => input.current?.select(), []));

  useEffect(() => {
    document.getElementById(resultId(current))?.scrollIntoView({ block: 'nearest' });
  }, [current]);

  const searchFor = (text: string) => {
    setQuery(text);
    setActive(0);
  };

  const open = (index: number) => {
    setActive(index);
    if (results[index]) jumpTo(results[index].nodeId);
  };

  const onKeyDown = (event: ReactKeyboardEvent) => {
    switch (event.key) {
      case 'ArrowDown': setActive(Math.min(current + 1, results.length - 1)); break;
      case 'ArrowUp': setActive(Math.max(current - 1, 0)); break;
      case 'Enter': open(current); break;
      case 'Escape': searchFor(''); break;
      default: return;
    }
    event.preventDefault();
  };

  return (
    <aside className="sidebar">
      <div className="search">
        <div className="search-field">
          <Search size={14} />
          <input
            ref={input}
            role="combobox"
            aria-label="Search filters, modules and pins"
            aria-expanded={searching}
            aria-controls="search-results"
            aria-activedescendant={searching && results.length > 0 ? resultId(current) : undefined}
            placeholder="Search"
            title="Search filters, modules and pins"
            value={query}
            onChange={(event) => searchFor(event.target.value)}
            onKeyDown={onKeyDown}
            spellCheck={false}
          />
          {searching ? (
            <button className="icon-button" onClick={() => searchFor('')} title="Clear"><X size={14} /></button>
          ) : (
            <kbd>Ctrl+K</kbd>
          )}
        </div>
      </div>

      {searching ? (
        <section className="sidebar-section">
          {results.length === 0 && <p className="hint">Nothing is called “{query.trim()}”.</p>}
          <ul className="module-list results" id="search-results" role="listbox">
            {results.map(({ nodeId, pinNames, filter, module }, index) => (
              <li key={nodeId} id={resultId(index)} role="option" aria-selected={index === current} className={`module-item${index === current ? ' selected' : ''}`} onClick={() => open(index)}>
                {filter && <FilterItemContent filter={filter} meta={filterTypeLabel(filter.type)} />}
                {module && <ModuleItemContent module={module} meta={pinNames.join(', ')} />}
              </li>
            ))}
          </ul>
        </section>
      ) : (
        <>
          <FilterPalette />
          <Lists />
          <Legend />
        </>
      )}
    </aside>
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
