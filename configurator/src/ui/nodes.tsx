import { Handle, Position, useUpdateNodeInternals, type NodeProps } from '@xyflow/react';
import { AlertTriangle, Blinds, CircuitBoard, Flame, Gauge, Lightbulb, Power, Repeat, SlidersHorizontal, Thermometer, ToggleLeft, type LucideIcon } from 'lucide-react';
import { useEffect, useMemo } from 'react';

import { pinKey, type PinDef } from '../api/model';
import { findPin } from '../domain/draft';
import { NODE_WIDTH, isSourceModule, orderModulePins } from '../domain/layout';
import { useStore, type FilterNode, type ModuleNode } from '../state/store';
import { useFilterStatus, useModule, useProblems } from './hooks';
import { filterTypeLabel, moduleTypeLabel, valueTypeClass } from './labels';
import { EditablePinName } from './PinName';

export function moduleIcon(type: string): LucideIcon {
  if (type === 'PushButtonWithTemperature' || type === 'Temperature') return Thermometer;
  if (type.startsWith('PushButton')) return ToggleLeft;
  if (type === 'Dimmer') return SlidersHorizontal;
  if (type === 'Input') return CircuitBoard;
  return Power;
}

export function filterIcon(type: string): LucideIcon {
  switch (type) {
    case 'Light': return Lightbulb;
    case 'Dimmer': return SlidersHorizontal;
    case 'Shutter': return Blinds;
    case 'Climate': return Thermometer;
    case 'HeatingSource': return Flame;
    case 'DigitalPassthrough': return Repeat;
    case 'TemperatureSensor': return Gauge;
    default: return ToggleLeft;
  }
}

/** Module pins face the filters */
function useHandleSide(nodeId: string, sourceByDefault: boolean): 'left' | 'right' {
  return useStore((s) => {
    const self = s.nodes.find((n) => n.id === nodeId);
    const filters = s.nodes.filter((n) => n.type === 'filter');
    if (!self || filters.length === 0) return sourceByDefault ? 'right' : 'left';
    const filtersX = filters.reduce((sum, n) => sum + n.position.x, 0) / filters.length;
    return self.position.x <= filtersX ? 'right' : 'left';
  });
}

export function ModuleNodeView({ id, data, selected }: NodeProps<ModuleNode>) {
  const module = useModule(data.address);
  const draft = useStore((s) => s.draft);
  const side = useHandleSide(id, module ? isSourceModule(module) : true);
  const updateNodeInternals = useUpdateNodeInternals();

  useEffect(() => updateNodeInternals(id), [id, side, updateNodeInternals]);

  const usedBy = useMemo(() => {
    const map = new Map<string, string[]>();
    for (const filter of draft) {
      for (const mapping of filter.connections) {
        if (mapping.address !== data.address) continue;
        const key = pinKey(mapping.remote);
        map.set(key, [...(map.get(key) ?? []), filter.name]);
      }
    }
    return map;
  }, [draft, data.address]);

  if (!module) return null;

  const Icon = moduleIcon(module.type);
  const pins = orderModulePins(module);
  const position = side === 'right' ? Position.Right : Position.Left;

  return (
    <div className={`node module-node side-${side}${selected ? ' selected' : ''}`} style={{ width: NODE_WIDTH }}>
      <header className="node-header">
        <span className="node-icon"><Icon size={15} /></span>
        <span className="node-title">{moduleTypeLabel(module.type)}</span>
        <span className="address-badge">A{module.address}</span>
      </header>
      <div className="pin-list">
        {pins.length === 0 && <div className="pin-empty">No pins</div>}
        {pins.map((pin) => {
          const key = pinKey(pin);
          const users = usedBy.get(key);
          return (
            <div key={key} className={`pin-row${users ? ' connected' : ''}`} title={users ? `Wired to ${users.join(', ')}` : undefined}>
              <span className="pin-direction">{pin.direction === 'I' ? '⇥' : '↦'}</span>
              <EditablePinName address={module.address} moduleType={module.type} pin={pin} />
              <span className="pin-key">{key}</span>
              <Handle
                id={key}
                type={pin.direction === 'O' ? 'source' : 'target'}
                position={position}
                className={`pin-handle ${valueTypeClass(pin.valueType)}${users ? ' connected' : ''}`}
              />
            </div>
          );
        })}
      </div>
    </div>
  );
}

function FilterPin({ pin, connected }: { pin: PinDef | undefined; connected: boolean }) {
  if (!pin) return <div className="filter-pin empty" />;
  const key = pinKey(pin);
  const input = pin.direction === 'I';
  return (
    <div className={`filter-pin ${input ? 'input' : 'output'}${connected ? ' connected' : ''}`}>
      <Handle
        id={key}
        type={input ? 'target' : 'source'}
        position={input ? Position.Left : Position.Right}
        className={`pin-handle ${valueTypeClass(pin.valueType)}${connected ? ' connected' : ''}`}
      />
      <span className="pin-label">{pin.name || key}</span>
    </div>
  );
}

export function FilterNodeView({ data, selected }: NodeProps<FilterNode>) {
  const filter = useStore((s) => s.draft.find((f) => f.key === data.key));
  const type = useStore((s) => s.filterTypes.find((t) => t.type === filter?.type));
  const applyError = useStore((s) => s.applyErrors[data.key]);
  const problems = useProblems().get(data.key);
  const status = useFilterStatus(data.key);

  if (!filter) return null;

  const Icon = filterIcon(filter.type);
  const rows = Math.max(type?.inputs.length ?? 0, type?.outputs.length ?? 0);
  const isConnected = (direction: 'I' | 'O', index: number) =>
    filter.connections.some((m) => m.local.direction === direction && m.local.index === index);
  const warning = applyError ?? problems?.[0];

  return (
    <div className={`node filter-node ft-${filter.type}${selected ? ' selected' : ''}${warning ? ' has-problem' : ''}`} style={{ width: NODE_WIDTH }}>
      <header className="node-header">
        <span className="node-icon"><Icon size={15} /></span>
        <span className="node-title" title={filter.name}>{filter.name}</span>
        {status !== 'applied' && <span className={`status-chip ${status}`}>{status === 'new' ? 'new' : 'edited'}</span>}
      </header>
      <div className="filter-type-line">{filterTypeLabel(filter.type)}</div>
      <div className="filter-pins">
        {rows === 0 && <div className="pin-empty">No pins</div>}
        {Array.from({ length: rows }, (_, i) => (
          <div className="filter-row" key={i}>
            <FilterPin pin={findPin(type, { direction: 'I', index: i })} connected={isConnected('I', i)} />
            <FilterPin pin={findPin(type, { direction: 'O', index: i })} connected={isConnected('O', i)} />
          </div>
        ))}
      </div>
      {warning && (
        <div className="node-warning" title={warning}>
          <AlertTriangle size={12} /> <span>{warning}</span>
        </div>
      )}
    </div>
  );
}

export const nodeTypes = { module: ModuleNodeView, filter: FilterNodeView };
