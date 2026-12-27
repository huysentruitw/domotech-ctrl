import { Radio, RotateCw, Trash2, Unplug, X } from 'lucide-react';
import { useEffect, useState } from 'react';

import { MAX_MAPPINGS_PER_FILTER, formatMapping, isValidSetting, pinKey, type FilterTypeDef, type Mapping, type SettingDef, type Settings } from '../api/model';
import { draftedIrCodes, findPin, parseNodeId, possibleMembers, validateName, type DraftFilter } from '../domain/draft';
import { parseIrSignal } from '../domain/irSignal';
import { orderModulePins } from '../domain/layout';
import { useStore } from '../state/store';
import { useFilterStatus, useModule, useProblems } from './hooks';
import { filterLabel, filterTypeHint, filterTypeLabel, formatDuration, isInHomeAssistant, moduleLabel, modulePinLabel, moduleTypeLabel, settingHint, settingLabel, unitLabel, valueTypeClass } from './labels';
import { ModuleNameField, PinNameField } from './ModuleNames';
import { filterIcon, moduleIcon } from './nodes';
import { ScheduleField } from './ScheduleField';

function NameField({ filter }: { filter: DraftFilter }) {
  const renameFilter = useStore((s) => s.renameFilter);
  const [value, setValue] = useState(filter.name);
  useEffect(() => setValue(filter.name), [filter.name, filter.key]);

  const problem = validateName(value);
  const commit = () => {
    if (!problem) renameFilter(filter.key, value);
    else setValue(filter.name);
  };

  return (
    <label className="field">
      <span className="field-label">Name</span>
      <input
        value={value}
        onChange={(event) => setValue(event.target.value)}
        onBlur={commit}
        onKeyDown={(event) => {
          if (event.key === 'Enter') (event.target as HTMLInputElement).blur();
          if (event.key === 'Escape') setValue(filter.name);
        }}
        spellCheck={false}
      />
      {problem && value !== filter.name && <span className="field-error">{problem}</span>}
      {isInHomeAssistant(filter.type) && <span className="field-hint">Also the device name in Home Assistant.</span>}
    </label>
  );
}

function MappingRow({ filter, mapping }: { filter: DraftFilter; mapping: Mapping }) {
  const filterType = useStore((s) => s.filterTypes.find((t) => t.type === filter.type));
  const module = useModule(mapping.address);
  const removeMapping = useStore((s) => s.removeMapping);

  const localPin = findPin(filterType, mapping.local);
  const remotePin = findPin(module, mapping.remote);
  const local = localPin?.name || pinKey(mapping.local);
  const remote = module && remotePin ? `${modulePinLabel(module.type, remotePin)} · ${module.name || `A${mapping.address}`}` : `A${mapping.address}:${pinKey(mapping.remote)}`;
  const incoming = mapping.local.direction === 'I';

  return (
    <li className="mapping-row" title={formatMapping(mapping)}>
      <span className={`type-dot ${valueTypeClass(localPin?.valueType ?? '')}`} />
      <span className="mapping-text">
        {incoming ? <><b>{remote}</b> → {local}</> : <>{local} → <b>{remote}</b></>}
      </span>
      <button className="icon-button" onClick={() => removeMapping(filter.key, mapping)} title="Unplug this wire">
        <Unplug size={14} />
      </button>
    </li>
  );
}

function SettingField({ def, value: stored, onChange }: { def: SettingDef; value: number; onChange: (value: number) => void }) {
  const [value, setValue] = useState(String(stored));
  useEffect(() => setValue(String(stored)), [stored]);

  const parsed = Number(value);
  const valid = value.trim() !== '' && isValidSetting(def, parsed);
  const commit = () => {
    if (valid && parsed !== stored) onChange(parsed);
    else if (!valid) setValue(String(stored));
  };

  return (
    <label className="setting">
      <span className="setting-label">{settingLabel(def.name)}</span>
      <span className="setting-input">
        <input
          type="number"
          inputMode="decimal"
          min={def.min}
          max={def.max}
          step={def.step}
          value={value}
          onChange={(event) => setValue(event.target.value)}
          onBlur={commit}
          onKeyDown={(event) => event.key === 'Enter' && (event.target as HTMLInputElement).blur()}
          className={valid ? undefined : 'invalid'}
        />
        <span className="setting-unit">{unitLabel(def.unit)}</span>
      </span>
      {def.unit === 'Seconds' && valid && parsed >= 60 && <span className="field-hint">{formatDuration(parsed)}</span>}
      {settingHint(def.name) && <span className="field-hint wide">{settingHint(def.name)}</span>}
    </label>
  );
}

interface SettingsFieldProps {
  /** Of the filter or module, so that what was typed for one does not show up at another */
  owner: string;
  defs: SettingDef[];
  values: Settings;
  onChange: (name: string, value: number) => void;
}

function SettingsField({ owner, defs, values, onChange }: SettingsFieldProps) {
  if (defs.length === 0) return null;
  return (
    <div className="field">
      <span className="field-label">Settings</span>
      <div className="settings">
        {defs.map((def) => (
          <SettingField key={`${owner}:${def.name}`} def={def} value={values[def.name] ?? def.default} onChange={(value) => onChange(def.name, value)} />
        ))}
      </div>
    </div>
  );
}

function MembersField({ group, type }: { group: DraftFilter; type: FilterTypeDef }) {
  const draft = useStore((s) => s.draft);
  const setGroupMember = useStore((s) => s.setGroupMember);
  const candidates = possibleMembers(type, draft).sort((a, b) => a.name.localeCompare(b.name));
  const members = new Set(group.members);

  return (
    <div className="field">
      <span className="field-label">Members <span className="count">{members.size}/{candidates.length}</span></span>
      {members.size === 0 && <p className="hint">Pick what this group switches off.</p>}
      <ul className="member-list">
        {candidates.map((filter) => (
          <li key={filter.key}>
            <label>
              <input type="checkbox" checked={members.has(filter.key)} onChange={(event) => setGroupMember(group.key, filter.key, event.target.checked)} />
              {filter.name}
              <span className="muted">{filterTypeLabel(filter.type)}</span>
            </label>
          </li>
        ))}
      </ul>
    </div>
  );
}

function FilterInspector({ filter }: { filter: DraftFilter }) {
  const filterTypes = useStore((s) => s.filterTypes);
  const setFilterSetting = useStore((s) => s.setFilterSetting);
  const removeFilter = useStore((s) => s.removeFilter);
  const applyError = useStore((s) => s.applyErrors[filter.key]);
  const draft = useStore((s) => s.draft);
  const groupNames = draft.filter((f) => f.members?.includes(filter.key)).map((f) => f.name);
  const problems = useProblems().get(filter.key) ?? [];
  const status = useFilterStatus(filter.key);
  const Icon = filterIcon(filter.type);
  const filterType = filterTypes.find((t) => t.type === filter.type);

  const sorted = [...filter.connections].sort(
    (a, b) => (a.local.direction === b.local.direction ? a.local.index - b.local.index : a.local.direction === 'I' ? -1 : 1),
  );

  return (
    <>
      <div className={`inspector-heading ft-${filter.type}`}>
        <span className="node-icon"><Icon size={16} /></span>
        <div>
          <div className="inspector-title">{filter.name}</div>
          <div className="inspector-subtitle">
            {filterTypeLabel(filter.type)} filter · {status === 'applied' ? 'on the controller' : status === 'new' ? 'not applied yet' : 'edited'}
          </div>
        </div>
      </div>

      {(applyError || problems.length > 0) && (
        <ul className="problems">
          {applyError && <li><b>Controller:</b> {applyError}</li>}
          {problems.map((problem) => <li key={problem}>{problem}</li>)}
        </ul>
      )}

      <div className="field">
        <p className="hint">{filterTypeHint(filter.type)}</p>
      </div>

      <NameField filter={filter} />

      <SettingsField owner={filter.key} defs={filterType?.settings ?? []} values={filter.settings} onChange={(name, value) => setFilterSetting(filter.key, name, value)} />

      {filterType?.memberTypes && <MembersField group={filter} type={filterType} />}

      {filterType?.scheduleValues && <ScheduleField filter={filter} values={filterType.scheduleValues} />}

      {groupNames.length > 0 && (
        <div className="field">
          <span className="field-label">In groups</span>
          <p className="hint">{groupNames.join(', ')}</p>
        </div>
      )}

      <div className="field">
        <span className="field-label">Wires <span className="count">{filter.connections.length}/{MAX_MAPPINGS_PER_FILTER}</span></span>
        {sorted.length === 0 ? (
          <p className="hint">Drag from a pin of this filter to a module pin.</p>
        ) : (
          <ul className="mapping-list">
            {sorted.map((mapping) => <MappingRow key={formatMapping(mapping)} filter={filter} mapping={mapping} />)}
          </ul>
        )}
      </div>

      <button className="button danger block" onClick={() => removeFilter(filter.key)}>
        <Trash2 size={15} /> Remove filter
      </button>
    </>
  );
}

function IrCodesField({ address }: { address: number }) {
  const learning = useStore((s) => s.learning);
  const learnIrCode = useStore((s) => s.learnIrCode);
  const cancelLearning = useStore((s) => s.cancelLearning);
  const busy = useStore((s) => s.busy);
  const isLearning = learning?.address === address;
  // The controller would put a new code on an output that a restored one is meant for
  const hasUnapplied = useStore((s) => draftedIrCodes(s.irCodes, address).length > 0);

  return (
    <div className="field">
      <span className="field-label">IR codes</span>
      <p className="hint" role="status">
        {isLearning
          ? `Point the remote at this module and briefly press the key${learning.output === undefined ? '' : ` for O${learning.output}`}.`
          : 'Learned codes are pins of this module, to name and wire like its buttons.'}
      </p>
      {isLearning ? (
        <button className="button block" onClick={cancelLearning}><X size={15} /> Cancel</button>
      ) : (
        <button className="button block" onClick={() => learnIrCode(address)} disabled={!!busy || !!learning || hasUnapplied} title={hasUnapplied ? 'Apply or discard the restored IR codes first' : undefined}>
          <Radio size={15} /> Learn an IR code
        </button>
      )}
    </div>
  );
}

function IrCodeButtons({ address, output, isWired }: { address: number; output: number; isWired: boolean }) {
  const learnIrCode = useStore((s) => s.learnIrCode);
  const forgetIrCode = useStore((s) => s.forgetIrCode);
  const isUnapplied = useStore((s) => draftedIrCodes(s.irCodes, address).some((c) => c.output === output));
  const disabled = useStore((s) => !!s.busy || !!s.learning) || isUnapplied;
  const unappliedHint = isUnapplied ? 'Apply or discard this restored code first' : undefined;

  return (
    <>
      <button className="icon-button" onClick={() => learnIrCode(address, output)} disabled={disabled} title={unappliedHint ?? 'Learn this code again, or another key for it'}>
        <RotateCw size={14} />
      </button>
      <button className="icon-button" onClick={() => forgetIrCode(address, output)} disabled={disabled || isWired} title={unappliedHint ?? (isWired ? 'Unplug its wires first to forget this code' : 'Forget this code')}>
        <Trash2 size={14} />
      </button>
    </>
  );
}

function IrSignalDrawing({ code }: { code: string }) {
  const { length, pulses } = parseIrSignal(code);
  return (
    <svg className="ir-signal" viewBox={`0 0 ${length} 1`} preserveAspectRatio="none" role="img" aria-label="Light pulses of this IR code">
      <path d={pulses.map((pulse) => `M${pulse.start} 0h${pulse.length}v1h-${pulse.length}z`).join('')} />
    </svg>
  );
}

function ModuleInspector({ address }: { address: number }) {
  const module = useModule(address);
  const applyError = useStore((s) => s.applyErrors[`module:${address}`]);
  const draft = useStore((s) => s.draft);
  const setModuleSetting = useStore((s) => s.setModuleSetting);
  const forgetModule = useStore((s) => s.forgetModule);
  const busy = useStore((s) => s.busy);
  if (!module) return null;

  const Icon = moduleIcon(module.type);
  const wiredFilters = draft.filter((f) => f.connections.some((m) => m.address === address));

  return (
    <>
      <div className="inspector-heading module">
        <span className="node-icon"><Icon size={16} /></span>
        <div>
          <div className="inspector-title">{moduleLabel(module)}</div>
          <div className="inspector-subtitle">{module.name ? `${moduleTypeLabel(module.type)} at bus address` : 'Bus address'} {module.address}</div>
        </div>
      </div>

      {applyError && (
        <ul className="problems">
          <li><b>Controller:</b> {applyError}</li>
        </ul>
      )}

      <ModuleNameField key={address} module={module} />

      <SettingsField owner={module.id} defs={module.settingDefs ?? []} values={module.settings ?? {}} onChange={(name, value) => setModuleSetting(address, name, value)} />

      {module.irCodes && <IrCodesField address={address} />}

      <div className="field">
        <span className="field-label">Pin names <span className="count">{module.inputs.length + module.outputs.length}</span></span>
        <span className="field-hint">Name the pins after what they are wired to; the controller stores the names.</span>
        <ul className="pin-table">
          {orderModulePins(module).map((pin) => {
            const irCode = pin.direction === 'O' ? module.irCodes?.[pin.index] : undefined;
            const users = draft.filter((f) => f.connections.some((m) => m.address === address && m.remote.direction === pin.direction && m.remote.index === pin.index));
            return (
              <li key={pinKey(pin)} title={users.length > 0 ? `Wired to ${users.map(filterLabel).join(', ')}` : 'Not wired'}>
                <span className={`type-dot ${valueTypeClass(pin.valueType)}${users.length > 0 ? '' : ' hollow'}`} />
                <span className="pin-key">{pinKey(pin)}</span>
                <div className="pin-name">
                  <PinNameField address={address} moduleType={module.type} pin={pin} />
                  {irCode !== undefined && <IrSignalDrawing code={irCode} />}
                </div>
                {irCode !== undefined && <IrCodeButtons address={address} output={pin.index} isWired={users.length > 0} />}
              </li>
            );
          })}
        </ul>
      </div>

      <div className="field">
        <span className="field-label">Used by</span>
        <p className="hint">{wiredFilters.length > 0 ? wiredFilters.map(filterLabel).join(', ') : 'No filter uses this module yet.'}</p>
      </div>

      <button className="button danger block" onClick={() => forgetModule(address)} disabled={!!busy}>
        <Trash2 size={15} /> Forget module
      </button>
    </>
  );
}

export function Inspector() {
  const selectedId = useStore((s) => {
    const selected = s.nodes.filter((n) => n.selected);
    return selected.length === 1 ? selected[0].id : null;
  });
  const ref = selectedId ? parseNodeId(selectedId) : null;
  const filter = useStore((s) => (ref?.kind === 'filter' ? s.draft.find((f) => f.key === ref.key) : undefined));
  const select = useStore((s) => s.select);

  return (
    <aside className="inspector">
      {ref && (
        <button className="icon-button inspector-close" onClick={() => select(null)} title="Close">
          <X size={15} />
        </button>
      )}
      {ref?.kind === 'filter' && filter && <FilterInspector filter={filter} />}
      {ref?.kind === 'module' && <ModuleInspector address={ref.address} />}
      {!ref && (
        <div className="inspector-empty">
          <h2>Getting around</h2>
          <ul className="tips">
            <li><b>Find</b> a filter, module or pin with <kbd>Ctrl</kbd>+<kbd>K</kbd>.</li>
            <li><b>Drag</b> a filter from the left onto the canvas.</li>
            <li><b>Wire</b> by dragging from a pin to a pin; colors must match.</li>
            <li><b>Select</b> a wire or filter and press <kbd>Delete</kbd> to remove it.</li>
            <li><b>Select</b> a filter or module to see only what it is connected to; the rest fades.</li>
            <li><b>Double-click</b> the title of a module or one of its pins to name it.</li>
            <li>Nothing reaches the controller until you <b>Apply</b> (<kbd>Ctrl</kbd>+<kbd>S</kbd>).</li>
          </ul>
        </div>
      )}
    </aside>
  );
}
