import { describe, expect, it } from 'vitest';

import { parseConnections, parseSchedule, type FilterConfig, type FilterTypeDef, type Mapping, type ModuleInfo, type PinDef } from '../api/model';
import {
  applyModuleSettings,
  applyNames,
  computeChanges,
  computeModuleChanges,
  connect,
  draftFromDevice,
  edgeId,
  isMappingApplied,
  parseEdgeId,
  pruneMembers,
  pruneModuleSettings,
  pruneNames,
  pruneSchedules,
  scheduleSources,
  resolveConnection,
  setMember,
  setModuleName,
  setModuleSetting,
  setPinName,
  settingValue,
  suggestName,
  toFilterDefinition,
  validateDraft,
  validateName,
  validatePinName,
  type DraftFilter,
} from './draft';
import { NODE_WIDTH, autoLayout, filterHeight, moduleHeight, moduleSide, orderModulePins } from './layout';

const pins = (direction: 'I' | 'O', count: number, valueType = 'DigitalValue'): PinDef[] =>
  Array.from({ length: count }, (_, index) => ({ direction, index, name: '', valueType }));

const MODULES: ModuleInfo[] = [
  { id: 'A3', type: 'PushButton', address: 3, name: '', inputs: [], outputs: pins('O', 8) },
  { id: 'A4', type: 'Dimmer', address: 4, name: '', inputs: pins('I', 4, 'DimmerControlValue'), outputs: [] },
  { id: 'A5', type: 'Teleruptor', address: 5, name: '', inputs: pins('I', 8), outputs: pins('O', 8) },
];

const TYPES: FilterTypeDef[] = [
  {
    type: 'Light',
    inputs: [{ direction: 'I', index: 0, name: 'Toggle', valueType: 'DigitalValue' }, { direction: 'I', index: 1, name: 'Feedback', valueType: 'DigitalValue' }],
    outputs: [{ direction: 'O', index: 0, name: 'Control', valueType: 'DigitalValue' }, { direction: 'O', index: 1, name: 'Feedback', valueType: 'DigitalValue' }],
    settings: [],
  },
  {
    type: 'Dimmer',
    inputs: [{ direction: 'I', index: 0, name: 'Toggle', valueType: 'DigitalValue' }],
    outputs: [{ direction: 'O', index: 0, name: 'Control', valueType: 'DimmerControlValue' }, { direction: 'O', index: 1, name: 'Feedback', valueType: 'DigitalValue' }],
    settings: [{ name: 'FadeTime', unit: 'Seconds', default: 2, min: 0, max: 10, step: 1 }],
  },
];

const m = (text: string): Mapping => parseConnections(text)![0];

const lamp = (connections = 'I0=A3:O1,O0=A5:I1,I1=A5:O1', extra: Partial<DraftFilter> = {}): DraftFilter => ({
  key: 'lamp',
  name: 'Lamp bureau',
  type: 'Light',
  connections: parseConnections(connections)!,
  settings: {},
  deviceId: '0000000b',
  ...extra,
});

const device = (id: string, name: string, type: string, connections: string, settings = {}): FilterConfig => ({
  id,
  name,
  type,
  connections: parseConnections(connections)!,
  settings,
});

describe('resolveConnection', () => {
  const context = { draft: [lamp('')], modules: MODULES, filterTypes: TYPES };

  it('maps a module output to a filter input', () => {
    const result = resolveConnection({ source: 'm:3', sourceHandle: 'O2', target: 'f:lamp', targetHandle: 'I0' }, context);
    expect(result).toEqual({ ok: true, filterKey: 'lamp', mapping: m('I0=A3:O2') });
  });

  it('maps a filter output to a module input', () => {
    const result = resolveConnection({ source: 'f:lamp', sourceHandle: 'O0', target: 'm:5', targetHandle: 'I7' }, context);
    expect(result).toEqual({ ok: true, filterKey: 'lamp', mapping: m('O0=A5:I7') });
  });

  it('refuses module to module and filter to filter', () => {
    expect(resolveConnection({ source: 'm:3', sourceHandle: 'O0', target: 'm:5', targetHandle: 'I0' }, context).ok).toBe(false);
    const twoFilters = { ...context, draft: [lamp(''), lamp('', { key: 'other', name: 'Other' })] };
    expect(resolveConnection({ source: 'f:lamp', sourceHandle: 'O0', target: 'f:other', targetHandle: 'I0' }, twoFilters).ok).toBe(false);
  });

  it('refuses mismatched value types', () => {
    const result = resolveConnection({ source: 'f:lamp', sourceHandle: 'O0', target: 'm:4', targetHandle: 'I0' }, context);
    expect(result).toEqual({ ok: false, reason: 'Dimmer level cannot be wired to On/off' });
  });

  it('refuses pins that do not exist', () => {
    expect(resolveConnection({ source: 'm:3', sourceHandle: 'O9', target: 'f:lamp', targetHandle: 'I0' }, context).ok).toBe(false);
  });
});

describe('connect', () => {
  it('adds the mapping', () => {
    const result = connect([lamp('I0=A3:O1')], 'lamp', m('O0=A5:I1'));
    expect(result.ok && result.draft[0].connections).toEqual([m('I0=A3:O1'), m('O0=A5:I1')]);
  });

  it('adds a wire to an occupied input', () => {
    const buttons = connect([lamp('I0=A3:O1')], 'lamp', m('I0=A3:O2'));
    expect(buttons.ok && buttons.draft[0].connections).toEqual([m('I0=A3:O1'), m('I0=A3:O2')]);

    const other = lamp('O0=A4:I1', { key: 'other', name: 'Other', type: 'Dimmer' });
    const channel = connect([lamp('', { type: 'Dimmer' }), other], 'lamp', m('O0=A4:I1'));
    expect(channel.ok && channel.draft.map((f) => f.connections.length)).toEqual([1, 1]);
  });

  it('lets one module output feed several filters', () => {
    const other = lamp('I0=A3:O1', { key: 'other', name: 'Other' });
    const result = connect([lamp(''), other], 'lamp', m('I0=A3:O1'));
    expect(result.ok && result.draft[1].connections).toHaveLength(1);
  });

  it('is a no-op for an existing wire', () => {
    const draft = [lamp('I0=A3:O1')];
    const result = connect(draft, 'lamp', m('I0=A3:O1'));
    expect(result.ok && result.draft).toBe(draft);
  });

  it('caps a filter at 16 connections', () => {
    const full = lamp(Array.from({ length: 16 }, (_, i) => `O0=A5:I${i}`).join(','));
    const result = connect([full], 'lamp', m('I0=A3:O0'));
    expect(result.ok).toBe(false);
  });
});

describe('computeChanges', () => {
  const onDevice = [device('0000000b', 'Lamp bureau', 'Light', 'I0=A3:O1,O0=A5:I1,I1=A5:O1'), device('0000000a', 'Wouter', 'Light', 'I0=A3:O0')];

  it('sees nothing when the draft matches, even in another order', () => {
    const draft = draftFromDevice(onDevice);
    draft[0].connections = [...draft[0].connections].reverse();
    expect(computeChanges(onDevice, draft)).toEqual([]);
  });

  it('sees creations, updates and removals', () => {
    const draft: DraftFilter[] = [
      lamp('I0=A3:O2,O0=A5:I1,I1=A5:O1', { name: 'Lamp keuken' }),
      { key: 'new', name: 'Hall', type: 'Light', connections: [m('I0=A3:O3')], settings: {} },
    ];
    const changes = computeChanges(onDevice, draft);
    expect(changes.map((c) => c.kind)).toEqual(['update', 'create', 'remove']);
    expect(changes[0].kind === 'update' && changes[0].details).toEqual(['renamed from "Lamp bureau"', '+1 wire', '−1 wire']);
    expect(changes[2].kind === 'remove' && changes[2].original.name).toBe('Wouter');
  });

  it('marks only new wires as unapplied', () => {
    const filter = lamp('I0=A3:O1,I0=A3:O7');
    expect(isMappingApplied(onDevice, filter, m('I0=A3:O1'))).toBe(true);
    expect(isMappingApplied(onDevice, filter, m('I0=A3:O7'))).toBe(false);
  });
});

describe('validateDraft', () => {
  const validate = (draft: DraftFilter[]) => validateDraft({ draft, modules: MODULES, filterTypes: TYPES });

  it('accepts a valid filter', () => {
    expect(validate([lamp()]).size).toBe(0);
  });

  it('wants a name, a unique one and at least one wire', () => {
    const problems = validate([lamp('', { key: 'a', name: 'Same' }), lamp('I0=A3:O1', { key: 'b', name: 'Same' }), lamp('I0=A3:O1', { key: 'c', name: ' ' })]);
    expect(problems.get('a')).toEqual(expect.arrayContaining([expect.stringMatching(/also named/), expect.stringMatching(/at least one pin/)]));
    expect(problems.get('b')).toEqual([expect.stringMatching(/also named/)]);
    expect(problems.get('c')).toBeDefined();
  });

  it('lets filters of different types have the same name', () => {
    expect(validate([lamp('I0=A3:O1', { key: 'a', name: 'Bureau' }), lamp('I0=A3:O1', { key: 'b', name: 'Bureau', type: 'Dimmer' })]).size).toBe(0);
  });

  it('flags wires to modules that are gone', () => {
    expect(validate([lamp('I0=A9:O1')]).get('lamp')).toEqual([expect.stringMatching(/A9, which is gone/)]);
  });
});

describe('helpers', () => {
  it('validates names the INI format can carry', () => {
    expect(validateName('Lamp bureau')).toBeNull();
    expect(validateName('a=b')).not.toBeNull();
    expect(validateName('[x]')).not.toBeNull();
    expect(validateName(' padded')).not.toBeNull();
  });

  it('round-trips edge ids, also for keys and names with odd characters', () => {
    const mapping = m('O1=A12:I3');
    expect(parseEdgeId(edgeId('k1x', mapping))).toEqual({ filterKey: 'k1x', mapping });
  });

  it('suggests the next free name', () => {
    expect(suggestName('Light', [lamp('', { name: 'Light 1' })])).toBe('Light 2');
  });
});

describe('settings', () => {
  const dimmer = (settings: Record<string, number>, extra: Partial<DraftFilter> = {}) =>
    lamp('I0=A3:O1', { key: 'dimmer', name: 'Spots', type: 'Dimmer', deviceId: '0000000c', settings, ...extra });

  it('sees a changed value, not a different order', () => {
    const onDevice = [device('0000000c', 'Spots', 'Dimmer', 'I0=A3:O1', { FadeTime: 2 })];
    expect(computeChanges(onDevice, [dimmer({ FadeTime: 2 })])).toEqual([]);
    expect(computeChanges(onDevice, [dimmer({ FadeTime: 3 })])[0]).toMatchObject({ kind: 'update', details: ['settings'] });
  });

  it('validates against the definition', () => {
    const validate = (settings: Record<string, number>) => validateDraft({ draft: [dimmer(settings)], modules: MODULES, filterTypes: TYPES }).get('dimmer') ?? [];
    expect(validate({ FadeTime: 4 })).toEqual([]);
    expect(validate({ FadeTime: 11 })).toEqual([expect.stringMatching(/between 0 and 10/)]);
    expect(validate({ FadeTime: 2.5 })).toEqual([expect.stringMatching(/steps of 1/)]);
    expect(validate({ Speed: 1 })).toEqual([expect.stringMatching(/no setting Speed/)]);
  });

  it('falls back to the default', () => {
    expect(settingValue(dimmer({}), TYPES[1], 'FadeTime')).toBe(2);
    expect(settingValue(dimmer({ FadeTime: 5 }), TYPES[1], 'FadeTime')).toBe(5);
  });
});

describe('pin names', () => {
  const named: ModuleInfo[] = MODULES.map((module) =>
    module.address === 4 ? { ...module, inputs: module.inputs.map((p) => (p.index === 1 ? { ...p, name: 'Kitchen' } : p)) } : module,
  );
  const I = (index: number) => ({ direction: 'I' as const, index });

  it('validates like the firmware', () => {
    expect(validatePinName('Living')).toBeNull();
    expect(validatePinName('')).toBeNull();
    expect(validatePinName('Kitchen, left')).not.toBeNull();
    expect(validatePinName(' Living')).not.toBeNull();
    expect(validatePinName('x'.repeat(33))).not.toBeNull();
    expect(validatePinName('a\tb')).not.toBeNull();
  });

  it('keeps only names that differ from the controller', () => {
    let names = setPinName({}, named, 4, I(0), 'Living');
    names = setPinName(names, named, 4, I(1), 'Kitchen'); // Unchanged
    names = setPinName(names, named, 4, I(2), '');         // Already unnamed
    expect(names).toEqual({ '4:I0': 'Living' });
    expect(setPinName(names, named, 4, I(0), '')).toEqual({});
  });

  it('applies the draft to the modules', () => {
    const modules = applyNames(named, { '4:I0': 'Living', '4:I1': '' });
    const dimmer = modules.find((m) => m.address === 4)!;
    expect(dimmer.inputs[0].name).toBe('Living');
    expect(dimmer.inputs[1].name).toBe('');
    expect(applyNames(named, {})).toBe(named);
  });

  it('lists the renames per module', () => {
    const changes = computeModuleChanges(named, { '4:I0': 'Living', '4:I1': '', '3:O0': 'Hall' }, {});
    expect(changes).toEqual([
      { kind: 'module', address: 3, moduleType: 'PushButton', renames: [{ pin: { direction: 'O', index: 0 }, from: '', to: 'Hall' }] },
      {
        kind: 'module',
        address: 4,
        moduleType: 'Dimmer',
        renames: [
          { pin: I(0), from: '', to: 'Living' },
          { pin: I(1), from: 'Kitchen', to: '' },
        ],
      },
    ]);
  });

  it('prunes names the controller now has and pins that are gone', () => {
    expect(pruneNames({ '4:I1': 'Kitchen', '4:I0': 'Living', '9:I0': 'Gone', '4:I99': 'Nope' }, named)).toEqual({ '4:I0': 'Living' });
  });
});

describe('module names', () => {
  const [buttons, dimmer, teleruptor] = MODULES;
  const named: ModuleInfo[] = [{ ...buttons, name: 'Hall buttons' }, dimmer, teleruptor];

  it('keeps only names that differ from the controller', () => {
    let names = setModuleName({}, named, 4, 'Fuse box');
    names = setModuleName(names, named, 3, 'Hall buttons'); // Unchanged
    expect(names).toEqual({ '4': 'Fuse box' });
    expect(setModuleName(names, named, 4, '')).toEqual({});
  });

  it('applies the draft to the modules, without touching their pins', () => {
    const modules = applyNames(named, { '3': '', '4': 'Fuse box' });
    expect(modules.map((m) => m.name)).toEqual(['', 'Fuse box', '']);
    expect(modules[1].inputs).toEqual(dimmer.inputs);
  });

  it('puts the name and the pins of a module in one change', () => {
    expect(computeModuleChanges(named, { '3': '', '4': 'Fuse box', '4:I0': 'Living' }, {})).toEqual([
      { kind: 'module', address: 3, moduleType: 'PushButton', rename: { from: 'Hall buttons', to: '' }, renames: [] },
      {
        kind: 'module',
        address: 4,
        moduleType: 'Dimmer',
        rename: { from: '', to: 'Fuse box' },
        renames: [{ pin: { direction: 'I', index: 0 }, from: '', to: 'Living' }],
      },
    ]);
  });

  it('prunes names the controller now has, and modules that are gone', () => {
    expect(pruneNames({ '3': 'Hall buttons', '4': 'Fuse box', '9': 'Gone' }, named)).toEqual({ '4': 'Fuse box' });
  });
});

describe('module settings', () => {
  const sensor: ModuleInfo = {
    id: 'A11',
    type: 'PushButtonWithTemperature',
    address: 11,
    name: '',
    inputs: [],
    outputs: pins('O', 1, 'TemperatureValue'),
    settingDefs: [{ name: 'TemperatureOffset', unit: 'Celsius', default: 0, min: -5, max: 5, step: 0.5 }],
    settings: { TemperatureOffset: 1 },
  };
  const modules = [...MODULES, sensor];

  it('keeps only values that differ from the controller', () => {
    const draft = setModuleSetting({}, modules, 11, 'TemperatureOffset', -1.5);
    expect(draft).toEqual({ '11:TemperatureOffset': -1.5 });
    expect(setModuleSetting(draft, modules, 11, 'TemperatureOffset', 1)).toEqual({});
  });

  it('applies the draft to the modules', () => {
    expect(applyModuleSettings(modules, { '11:TemperatureOffset': 0 }).map((m) => m.settings)).toEqual([undefined, undefined, undefined, { TemperatureOffset: 0 }]);
  });

  it('puts the name and the settings of a module in one change', () => {
    expect(computeModuleChanges(modules, { '11': 'Hall' }, { '11:TemperatureOffset': -1.5 })).toEqual([
      {
        kind: 'module',
        address: 11,
        moduleType: 'PushButtonWithTemperature',
        rename: { from: '', to: 'Hall' },
        renames: [],
        settings: [{ name: 'TemperatureOffset', unit: 'Celsius', to: -1.5 }],
      },
    ]);
  });

  it('prunes what the controller has or cannot store', () => {
    const prune = (value: number) => pruneModuleSettings({ '11:TemperatureOffset': value }, modules);
    expect([prune(1), prune(6), prune(0.3)]).toEqual([{}, {}, {}]);
    expect(pruneModuleSettings({ '11:Unknown': 1, '3:TemperatureOffset': 1, '9:TemperatureOffset': 1 }, modules)).toEqual({});
  });
});

describe('layout', () => {
  it('interleaves channel pins, input first', () => {
    const order = orderModulePins(MODULES[2]).slice(0, 4).map((p) => `${p.direction}${p.index}`);
    expect(order).toEqual(['I0', 'O0', 'I1', 'O1']);
  });

  const button = (address: number): ModuleInfo => ({ id: `A${address}`, type: 'PushButton', address, name: '', inputs: [], outputs: pins('O', 8) });
  const relay = (address: number): ModuleInfo => ({ id: `A${address}`, type: 'Teleruptor', address, name: '', inputs: pins('I', 8), outputs: pins('O', 8) });
  const light = (key: string, connections: string) => lamp(connections, { key });

  const expectNoOverlap = (modules: ModuleInfo[], draft: DraftFilter[], aspect?: number) => {
    const positions = autoLayout(modules, draft, TYPES, aspect);
    const boxes = [
      ...modules.map((module) => ({ id: `m:${module.address}`, height: moduleHeight(module) })),
      ...draft.map((filter) => ({ id: `f:${filter.key}`, height: filterHeight(TYPES.find((t) => t.type === filter.type)) })),
    ].map(({ id, height }) => ({ id, height, ...positions[id] }));

    for (const box of boxes) expect([box.id, Number.isFinite(box.x) && Number.isFinite(box.y)]).toEqual([box.id, true]);
    for (const [i, a] of boxes.entries()) {
      for (const b of boxes.slice(i + 1)) {
        const apart = a.x + NODE_WIDTH <= b.x || b.x + NODE_WIDTH <= a.x || a.y + a.height <= b.y || b.y + b.height <= a.y;
        expect([a.id, b.id, apart]).toEqual([a.id, b.id, true]);
      }
    }
  };

  it('puts a filter between the module that feeds it and the module it drives', () => {
    const positions = autoLayout(MODULES, [lamp()], TYPES);
    expect(positions['m:3'].x).toBeLessThan(positions['f:lamp'].x);
    expect(positions['f:lamp'].x).toBeLessThan(positions['m:5'].x);
  });

  it('gives every driven module a block with its own filters and sources', () => {
    const modules = [button(1), button(2), relay(11), relay(12)];
    const draft = [light('a', 'I0=A1:O0,O0=A11:I0,I1=A11:O0'), light('b', 'I0=A2:O0,O0=A12:I0,I1=A12:O0')];
    const positions = autoLayout(modules, draft, TYPES);
    const fromDriver = (id: string, driver: string) => positions[id].x - positions[driver].x;

    expect([positions['m:11'].x, positions['m:11'].y]).not.toEqual([positions['m:12'].x, positions['m:12'].y]);
    expect(fromDriver('f:a', 'm:11')).toBe(fromDriver('f:b', 'm:12'));
    expect(fromDriver('m:1', 'm:11')).toBe(fromDriver('m:2', 'm:12'));
  });

  it('puts a source module with the block it feeds most', () => {
    const modules = [button(1), relay(11), relay(12)];
    const draft = [light('a', 'I0=A1:O0,O0=A11:I0'), light('b', 'I0=A1:O1,O0=A12:I0'), light('c', 'I0=A1:O2,O0=A12:I1')];
    const positions = autoLayout(modules, draft, TYPES);
    expect(positions['f:b'].x - positions['m:1'].x).toBe(420);
    expect(positions['f:c'].x - positions['m:1'].x).toBe(420);
  });

  it('orders the filters like the pins they drive', () => {
    const draft = [light('low', 'O0=A5:I6'), light('high', 'O0=A5:I0'), light('middle', 'O0=A5:I3')];
    const positions = autoLayout(MODULES, draft, TYPES);
    expect(positions['f:high'].y).toBeLessThan(positions['f:middle'].y);
    expect(positions['f:middle'].y).toBeLessThan(positions['f:low'].y);
  });

  it('keeps a filter that drives nothing with the module it reads', () => {
    const positions = autoLayout([button(1), relay(11)], [light('sensor', 'I0=A1:O0')], TYPES);
    expect(positions['f:sensor'].x - positions['m:1'].x).toBe(420);
    expect(positions['f:sensor'].y).toBeLessThan(positions['m:11'].y);
  });

  it('keeps a driven module with its filters when those have more wires to another one', () => {
    const modules = [relay(11), relay(12)];
    const positions = autoLayout(modules, [light('a', 'O0=A12:I0,I0=A11:O0,I1=A11:O1')], TYPES);
    expect(positions['m:12'].x).toBe(positions['m:11'].x);
    expect(positions['f:a'].x).toBeLessThan(positions['m:12'].x);
    expectNoOverlap(modules, [light('a', 'O0=A12:I0,I0=A11:O0,I1=A11:O1')]);
  });

  it('puts modules and filters without wires below the rest', () => {
    const positions = autoLayout(MODULES, [lamp(), light('unwired', '')], TYPES);
    const bottom = positions['m:5'].y + moduleHeight(MODULES[2]);
    expect(positions['m:4'].y).toBeGreaterThan(bottom);
    expect(positions['f:unwired'].y).toBeGreaterThan(bottom);
  });

  it('spreads a large installation over the canvas without overlap', () => {
    const relays = Array.from({ length: 8 }, (_, i) => relay(20 + i));
    const buttons = Array.from({ length: 16 }, (_, i) => button(1 + i));
    const draft = Array.from({ length: 40 }, (_, i) => light(`l${i}`, `I0=A${1 + (i % 13)}:O${i % 8},O0=A${20 + (i % 7)}:I${Math.floor(i / 7)},I1=A${20 + (i % 7)}:O${Math.floor(i / 7)}`));
    expectNoOverlap([...relays, ...buttons], [...draft, light('unwired', '')]);

    const positions = Object.values(autoLayout([...relays, ...buttons], draft, TYPES));
    const width = Math.max(...positions.map((p) => p.x)) + NODE_WIDTH;
    const height = Math.max(...positions.map((p) => p.y));
    expect(width / height).toBeGreaterThan(0.7);
    expect(width / height).toBeLessThan(3);
  });

  it('follows the shape of the canvas', () => {
    const modules = [...Array.from({ length: 8 }, (_, i) => relay(20 + i)), button(1), button(2), button(3)];
    const draft = Array.from({ length: 40 }, (_, i) => light(`l${i}`, `${i % 8 < 2 ? `I0=A${1 + (i % 8)}:O${i % 7},` : ''}O0=A${20 + (i % 8)}:I${Math.floor(i / 8)}`));
    const size = (aspect: number) => {
      expectNoOverlap(modules, draft, aspect);
      const positions = Object.values(autoLayout(modules, draft, TYPES, aspect));
      return { width: Math.max(...positions.map((p) => p.x)) + NODE_WIDTH, height: Math.max(...positions.map((p) => p.y)) };
    };

    expect(size(5).width).toBeGreaterThan(size(1.5).width);
    expect(size(5).height).toBeLessThan(size(1.5).height);
    expect(size(0.6).width).toBeLessThan(size(1.5).width);
  });

  it('puts modules without wires on the right of a wide canvas', () => {
    const positions = autoLayout(MODULES, [lamp()], TYPES, 5);
    expect(positions['m:4'].x).toBeGreaterThan(positions['m:5'].x + NODE_WIDTH);
    expect(positions['m:4'].y).toBe(0);
  });

  it('keeps no space for input modules a block does not have', () => {
    const positions = autoLayout([relay(11), relay(12)], [light('a', 'O0=A11:I0'), light('b', 'O0=A12:I0')], TYPES, 4);
    expect(positions['f:a'].x).toBe(0);
    expect(positions['f:b'].x - positions['m:11'].x).toBeLessThan(2 * NODE_WIDTH);
  });

  it('places modules without filters, filters without modules, and nothing at all', () => {
    expectNoOverlap(MODULES, []);
    expectNoOverlap([], [lamp(), light('other', '')]);
    expect(autoLayout([], [], TYPES)).toEqual({});
  });

  it('puts module pins on the side most wires run to', () => {
    const x: Record<string, number> = { 'm:5': 500, 'f:a': 0, 'f:b': 1000, 'f:c': 1200 };
    const side = (draft: DraftFilter[]) => moduleSide(5, draft, (id) => x[id]);
    const [a, b, c] = [light('a', 'O0=A5:I0'), light('b', 'O0=A5:I1'), light('c', 'O0=A5:I2')];
    expect(side([a])).toBe('left');
    expect(side([a, b, c])).toBe('right');
    expect(side([a, b])).toBeUndefined();
    expect(side([light('b', 'I0=A3:O0')])).toBeUndefined();
  });
});

describe('groups', () => {
  const types: FilterTypeDef[] = [...TYPES, { type: 'Group', inputs: [], outputs: [], settings: [], memberTypes: ['Light', 'Dimmer'] }];
  const onDevice: FilterConfig[] = [
    { ...device('g', 'Downstairs', 'Group', 'I0=A3:O7'), members: ['a', 'b'] },
    device('a', 'Hall', 'Light', 'O0=A5:I1'),
    device('b', 'Living', 'Dimmer', 'O0=A4:I1'),
    device('c', 'Kitchen', 'Light', 'O0=A5:I2'),
  ];
  const load = () => draftFromDevice(onDevice);
  const details = (draft: DraftFilter[]) => computeChanges(onDevice, draft).map((c) => (c.kind === 'update' ? c.details : c.kind));

  it('refers to its members by key', () => {
    const draft = load();
    expect(draft[0].members).toEqual([draft[1].key, draft[2].key]);
    expect(details(draft)).toEqual([]);
  });

  it('ignores a member that no longer exists', () => {
    const stale = [{ ...onDevice[0], members: ['a', 'x'] }, ...onDevice.slice(1)];
    expect(computeChanges(stale, draftFromDevice(stale))).toEqual([]);
  });

  it('counts added and removed members, whatever their order', () => {
    const draft = load();
    const [group, hall, , kitchen] = draft;
    expect(details(setMember(draft, group.key, kitchen.key, true))).toEqual([['+1 member']]);
    expect(details(setMember(draft, group.key, hall.key, false))).toEqual([['−1 member']]);
    expect(details(setMember(setMember(draft, group.key, hall.key, false), group.key, hall.key, true))).toEqual([]);
  });

  it('drops members that are gone or cannot be one', () => {
    const draft = load();
    const [, hall, living] = draft;
    expect(pruneMembers(draft, types)[0]).toBe(draft[0]);
    expect(pruneMembers(draft.filter((f) => f !== hall), types)[0].members).toEqual([living.key]);
    expect(pruneMembers(draft.map((f) => (f === living ? { ...f, type: 'Shutter' } : f)), types)[0].members).toEqual([hall.key]);
  });

  it('sends members only for a type that has them', () => {
    const [group, hall] = load();
    expect(toFilterDefinition(group, types[2], (key) => `id of ${key}`).members).toEqual(group.members!.map((key) => `id of ${key}`));
    expect(toFilterDefinition({ ...group, members: undefined }, types[2], (key) => key).members).toEqual([]);
    expect(toFilterDefinition(hall, types[0], (key) => key).members).toBeUndefined();
  });
});

describe('schedules', () => {
  const types: FilterTypeDef[] = [...TYPES, { type: 'Climate', inputs: [], outputs: [], settings: [], scheduleValues: ['Day', 'Night'] }];
  const onDevice: FilterConfig[] = [
    { ...device('a', 'Bathroom', 'Climate', 'O0=A5:I1'), schedule: parseSchedule('12345 05:45 Day,12345 08:00 Night')! },
    device('b', 'Living', 'Climate', 'O0=A5:I2'),
  ];
  const withSchedule = (text: string) => draftFromDevice(onDevice).map((f, i) => (i === 0 ? { ...f, schedule: parseSchedule(text)! } : f));
  const details = (draft: DraftFilter[]) => computeChanges(onDevice, draft).map((c) => (c.kind === 'update' ? c.details : c.kind));

  it('is a change when it differs, whatever the order', () => {
    expect(details(draftFromDevice(onDevice))).toEqual([]);
    expect(details(withSchedule('12345 08:00 Night,12345 05:45 Day'))).toEqual([]);
    expect(details(withSchedule('12345 06:00 Day,12345 08:00 Night'))).toEqual([['schedule']]);
    expect(details(withSchedule(''))).toEqual([['schedule']]);
  });

  it('is only sent for a type that has one, also when empty', () => {
    const [bathroom, living] = draftFromDevice(onDevice);
    expect(toFilterDefinition(bathroom, types[2], (key) => key).schedule).toEqual(onDevice[0].schedule);
    expect(toFilterDefinition(living, types[2], (key) => key).schedule).toEqual([]);
    expect(toFilterDefinition(living, types[0], (key) => key).schedule).toBeUndefined();
  });

  it('is dropped when the controller does not support it', () => {
    const draft = draftFromDevice(onDevice);
    expect(pruneSchedules(draft, types)).toEqual(draft);
    expect(pruneSchedules(draft, types.map((t) => ({ ...t, scheduleValues: undefined })))[0].schedule).toBeUndefined();
  });

  it('can be copied from filters with the same values', () => {
    const lightTypes = ['Light', 'Dimmer'].map((type) => ({ type, inputs: [], outputs: [], settings: [], scheduleValues: ['Enabled', 'Disabled'] }));
    const [bathroom, living, hall, stairs] = draftFromDevice([
      ...onDevice,
      device('c', 'Hall', 'Light', 'O0=A5:I3'),
      { ...device('d', 'Stairs', 'Dimmer', 'O0=A4:I3'), schedule: parseSchedule('1234567 22:00 Enabled')! },
    ]);
    const sources = (filter: DraftFilter) => scheduleSources([bathroom, living, hall, stairs], filter, [types[2], ...lightTypes]).map((f) => f.name);
    expect(sources(living)).toEqual(['Bathroom']);
    expect(sources(bathroom)).toEqual([]);
    expect(sources(hall)).toEqual(['Stairs']);
  });

  it('reports its problems', () => {
    const [bathroom] = withSchedule('1 05:45 Day,1 05:45 Night');
    expect(validateDraft({ draft: [bathroom], modules: MODULES, filterTypes: types }).get(bathroom.key)).toContain('Monday 05:45 is in the schedule twice');
  });
});
