import { Handle, Position, useUpdateNodeInternals, type NodeProps } from '@xyflow/react';
import { AlertTriangle, Blinds, CircuitBoard, Flame, Gauge, Layers, Lightbulb, Power, Repeat, SlidersHorizontal, Thermometer, ToggleLeft, type LucideIcon } from 'lucide-react';
import { useEffect, useMemo } from 'react';

import { pinKey, type PinDef } from '../api/model';
import { NODE_WIDTH, filterPinColumns, isSourceModule, moduleSide, orderModulePins } from '../domain/layout';
import { useStore, type FilterNode, type ModuleNode } from '../state/store';
import { useFaded, useFilterStatus, useModule, useProblems } from './hooks';
import { filterLabel, filterTypeLabel, moduleTypeLabel, valueTypeClass } from './labels';
import { EditableModuleName, EditablePinName } from './ModuleNames';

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
    case 'Group': return Layers;
    default: return ToggleLeft;
  }
}

/** Arrow pointing the way the signal flows: into the node for inputs, out of it for outputs */
function handleClass(pin: PinDef, side: 'left' | 'right', connected: boolean): string {
  const pointsRight = (pin.direction === 'O') === (side === 'right');
  return `pin-handle ${pin.direction === 'I' ? 'pin-in' : 'pin-out'} points-${pointsRight ? 'right' : 'left'} ${valueTypeClass(pin.valueType)}${connected ? ' connected' : ''}`;
}

/** Module pins face the filters they are wired to */
function useHandleSide(address: number, sourceByDefault: boolean): 'left' | 'right' {
  const side = useStore((s) => {
    const x = new Map(s.nodes.map((n) => [n.id, n.position.x]));
    return moduleSide(address, s.draft, (id) => x.get(id));
  });
  return side ?? (sourceByDefault ? 'right' : 'left');
}

export function ModuleNodeView({ id, data, selected }: NodeProps<ModuleNode>) {
  const module = useModule(data.address);
  const draft = useStore((s) => s.draft);
  const side = useHandleSide(data.address, module ? isSourceModule(module) : true);
  const updateNodeInternals = useUpdateNodeInternals();
  const faded = useFaded(id);

  useEffect(() => updateNodeInternals(id), [id, side, updateNodeInternals]);

  const usedBy = useMemo(() => {
    const map = new Map<string, string[]>();
    for (const filter of draft) {
      for (const mapping of filter.connections) {
        if (mapping.address !== data.address) continue;
        const key = pinKey(mapping.remote);
        map.set(key, [...(map.get(key) ?? []), filterLabel(filter)]);
      }
    }
    return map;
  }, [draft, data.address]);

  if (!module) return null;

  const Icon = moduleIcon(module.type);
  const pins = orderModulePins(module);
  const position = side === 'right' ? Position.Right : Position.Left;

  return (
    <div className={`node module-node side-${side}${selected ? ' selected' : ''}${faded ? ' faded' : ''}`} style={{ width: NODE_WIDTH }}>
      <header className="node-header">
        <span className="node-icon"><Icon size={15} /></span>
        <div className="node-heading">
          <EditableModuleName module={module} />
          {module.name && <span className="node-subtitle">{moduleTypeLabel(module.type)}</span>}
        </div>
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
                className={handleClass(pin, side, !!users)}
              />
            </div>
          );
        })}
      </div>
    </div>
  );
}

function FilterPin({ pin, side, connected }: { pin: PinDef | undefined; side: 'left' | 'right'; connected: boolean }) {
  if (!pin) return <div className="filter-pin empty" />;
  const key = pinKey(pin);
  return (
    <div className={`filter-pin side-${side} ${pin.direction === 'I' ? 'input' : 'output'}${connected ? ' connected' : ''}`}>
      <Handle
        id={key}
        type={pin.direction === 'I' ? 'target' : 'source'}
        position={side === 'left' ? Position.Left : Position.Right}
        className={handleClass(pin, side, connected)}
      />
      <span className="pin-label">{pin.name || key}</span>
    </div>
  );
}

export function FilterNodeView({ id, data, selected }: NodeProps<FilterNode>) {
  const filter = useStore((s) => s.draft.find((f) => f.key === data.key));
  const type = useStore((s) => s.filterTypes.find((t) => t.type === filter?.type));
  const applyError = useStore((s) => s.applyErrors[data.key]);
  const problems = useProblems().get(data.key);
  const status = useFilterStatus(data.key);
  const faded = useFaded(id);

  if (!filter) return null;

  const Icon = filterIcon(filter.type);
  const { left, right } = filterPinColumns(type);
  const rows = Math.max(left.length, right.length);
  const isConnected = (pin: PinDef | undefined) =>
    !!pin && filter.connections.some((m) => m.local.direction === pin.direction && m.local.index === pin.index);
  const warning = applyError ?? problems?.[0];

  return (
    <div className={`node filter-node ft-${filter.type}${selected ? ' selected' : ''}${warning ? ' has-problem' : ''}${faded ? ' faded' : ''}`} style={{ width: NODE_WIDTH }}>
      <header className="node-header">
        <span className="node-icon"><Icon size={15} /></span>
        <span className="node-title" title={filter.name}>{filter.name}</span>
        {status !== 'applied' && <span className={`status-chip ${status}`}>{status === 'new' ? 'new' : 'edited'}</span>}
      </header>
      <div className="filter-type-line">
        {filterTypeLabel(filter.type)}
        {type?.memberTypes && ` · ${filter.members?.length ?? 0} member${filter.members?.length === 1 ? '' : 's'}`}
      </div>
      <div className="filter-pins">
        {rows === 0 && <div className="pin-empty">No pins</div>}
        {Array.from({ length: rows }, (_, i) => (
          <div className="filter-row" key={i}>
            <FilterPin pin={left[i]} side="left" connected={isConnected(left[i])} />
            <FilterPin pin={right[i]} side="right" connected={isConnected(right[i])} />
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
