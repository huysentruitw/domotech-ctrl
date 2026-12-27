import { describe, expect, it } from 'vitest';

import { parseConnections, parseSchedule, type FilterConfig, type FilterTypeDef, type ModuleInfo, type PinDef } from '../api/model';
import { BACKUP_FORMAT, backupFileName, createBackup, parseBackup, restoreBackup, serializeBackup, type Backup } from './backup';
import { computeChanges, computeModuleChanges, filterNodeId, moduleNodeId, validateDraft } from './draft';

const pins = (direction: 'I' | 'O', count: number, names: Record<number, string> = {}): PinDef[] =>
  Array.from({ length: count }, (_, index) => ({ direction, index, name: names[index] ?? '', valueType: 'DigitalValue' }));

const MODULES: ModuleInfo[] = [
  { id: 'A3', type: 'PushButton', address: 3, name: '', inputs: [], outputs: pins('O', 8, { 0: 'Bureau door', 1: 'Living door' }) },
  { id: 'A5', type: 'Teleruptor', address: 5, name: '', inputs: pins('I', 8, { 0: 'Bureau' }), outputs: pins('O', 8) },
];

const TYPES: FilterTypeDef[] = [
  { type: 'Light', inputs: pins('I', 2), outputs: pins('O', 2), settings: [] },
  { type: 'Switch', inputs: pins('I', 2), outputs: pins('O', 2), settings: [{ name: 'Delay', unit: 'Seconds', default: 0, min: 0, max: 10, step: 1 }] },
];

const filter = (id: string, name: string, type: string, connections: string, settings = {}): FilterConfig => ({
  id,
  name,
  type,
  connections: parseConnections(connections)!,
  settings,
});

const FILTERS: FilterConfig[] = [
  filter('1a2b3c01', 'Lamp bureau', 'Light', 'I0=A3:O0,O0=A5:I0,I1=A5:O0'),
  filter('1a2b3c03', 'Garden', 'Switch', 'I0=A3:O2,O0=A5:I1', { Delay: 2 }),
];

const LAYOUT = { 'module:3': { x: 0, y: 10 }, 'module:5': { x: 840, y: 0 }, 'filter:1a2b3c01': { x: 420, y: 40 } };

const backup = (): Backup => createBackup(MODULES, FILTERS, LAYOUT, new Date('2026-12-09T20:00:00Z'));

describe('createBackup', () => {
  it('keeps the named pins of each module and the filters, with their positions', () => {
    expect(backup()).toEqual({
      createdAt: '2026-12-09T20:00:00.000Z',
      modules: [
        { address: 3, type: 'PushButton', name: '', pinNames: { O0: 'Bureau door', O1: 'Living door' }, position: { x: 0, y: 10 } },
        { address: 5, type: 'Teleruptor', name: '', pinNames: { I0: 'Bureau' }, position: { x: 840, y: 0 } },
      ],
      filters: [
        { name: 'Lamp bureau', type: 'Light', connections: FILTERS[0].connections, settings: {}, position: { x: 420, y: 40 } },
        { name: 'Garden', type: 'Switch', connections: FILTERS[1].connections, settings: { Delay: 2 } },
      ],
    });
  });

  it('writes versioned JSON without filter ids', () => {
    const json = JSON.parse(serializeBackup(backup()));
    expect(json).toMatchObject({ format: BACKUP_FORMAT, version: 1, createdAt: '2026-12-09T20:00:00.000Z' });
    expect(json.filters[0]).toEqual({ name: 'Lamp bureau', type: 'Light', connections: 'I0=A3:O0,O0=A5:I0,I1=A5:O0', settings: {}, position: { x: 420, y: 40 } });
    expect(serializeBackup(backup())).not.toContain('1a2b3c');
  });
});

describe('parseBackup', () => {
  const corrupt = (change: (json: Record<string, any>) => void): string => {
    const json = JSON.parse(serializeBackup(backup()));
    change(json);
    return JSON.stringify(json);
  };

  it('reads back what was written', () => {
    expect(parseBackup(serializeBackup(backup()))).toEqual({ ok: true, backup: backup() });
  });

  it('accepts modules without pin names and filters without settings or positions', () => {
    const text = corrupt((json) => {
      delete json.modules[0].pinNames;
      delete json.filters[1].settings;
      delete json.filters[0].position;
    });
    const parsed = parseBackup(text);
    expect(parsed.ok && parsed.backup.modules[0].pinNames).toEqual({});
    expect(parsed.ok && parsed.backup.filters[1].settings).toEqual({});
    expect(parsed.ok && parsed.backup.filters[0].position).toBeUndefined();
  });

  it('refuses other files', () => {
    expect(parseBackup('[Filter]\nName=Lamp')).toEqual({ ok: false, reason: 'The file is not a configurator backup' });
    expect(parseBackup('{"format":"something-else"}')).toEqual({ ok: false, reason: 'The file is not a configurator backup' });
  });

  it('refuses a backup from a newer configurator', () => {
    expect(parseBackup(corrupt((json) => (json.version = 5)))).toEqual({ ok: false, reason: 'The backup comes from a newer version of the configurator' });
  });

  it('points at the damaged part', () => {
    expect(parseBackup(corrupt((json) => delete json.filters))).toEqual({ ok: false, reason: 'The backup is damaged' });
    expect(parseBackup(corrupt((json) => (json.filters[1].connections = 'I0=B3')))).toEqual({ ok: false, reason: 'Filter 2 in the backup is damaged' });
    expect(parseBackup(corrupt((json) => (json.filters[0].settings = { Delay: 'long' })))).toEqual({ ok: false, reason: 'Filter 1 in the backup is damaged' });
    expect(parseBackup(corrupt((json) => (json.modules[0].name = 5)))).toEqual({ ok: false, reason: 'Module 1 in the backup is damaged' });
    expect(parseBackup(corrupt((json) => (json.modules[1].pinNames = { Input0: 'Bureau' })))).toEqual({ ok: false, reason: 'Module 2 in the backup is damaged' });
    expect(parseBackup(corrupt((json) => (json.modules[0].address = '3')))).toEqual({ ok: false, reason: 'Module 1 in the backup is damaged' });
  });
});

describe('restoreBackup', () => {
  it('changes nothing on the controller it was taken from', () => {
    const restored = restoreBackup(backup(), MODULES, FILTERS);
    expect(computeChanges(FILTERS, restored.draft)).toEqual([]);
    expect(computeModuleChanges(MODULES, restored.names, restored.moduleSettings)).toEqual([]);
    expect(restored.warnings).toEqual([]);
  });

  it('updates the filter with the same name and type, and replaces the rest', () => {
    const device = [
      filter('ffff0001', 'Lamp bureau', 'Light', 'I0=A3:O5,O0=A5:I0'),
      filter('ffff0002', 'Garden', 'Light', 'I0=A3:O2,O0=A5:I1'),
      filter('ffff0003', 'Hall', 'Switch', 'I0=A3:O3,O0=A5:I3'),
    ];
    const restored = restoreBackup(backup(), MODULES, device);

    expect(restored.draft.map((f) => [f.name, f.deviceId])).toEqual([['Lamp bureau', 'ffff0001'], ['Garden', undefined]]);
    expect(computeChanges(device, restored.draft).map((c) => `${c.kind} ${c.kind === 'remove' ? c.original.name : c.filter.name}`)).toEqual([
      'update Lamp bureau',
      'create Garden',
      'remove Garden',
      'remove Hall',
    ]);
  });

  it('matches each controller filter once', () => {
    const twice: Backup = { ...backup(), filters: [backup().filters[0], backup().filters[0]] };
    const restored = restoreBackup(twice, MODULES, FILTERS);
    expect(restored.draft.map((f) => f.deviceId)).toEqual(['1a2b3c01', undefined]);
  });

  it('names the pins like the backup and unnames the others', () => {
    const renamed = MODULES.map((m) => (m.address === 5 ? { ...m, inputs: pins('I', 8, { 0: 'Office', 1: 'Garden' }) } : m));
    const restored = restoreBackup(backup(), renamed, FILTERS);
    expect(restored.names).toEqual({ '5:I0': 'Bureau', '5:I1': '' });
  });

  it('names the modules like the backup', () => {
    const name = (names: string[]) => MODULES.map((m, i) => ({ ...m, name: names[i] }));
    const saved = createBackup(name(['Hall buttons', '']), FILTERS, LAYOUT, new Date());
    const parsed = parseBackup(serializeBackup(saved));
    expect(parsed.ok && parsed.backup.modules.map((m) => m.name)).toEqual(['Hall buttons', '']);

    expect(restoreBackup(saved, name(['', 'Fuse box']), FILTERS)).toMatchObject({ names: { '3': 'Hall buttons', '5': '' }, warnings: [] });
    // Taken before modules had names: leaves them alone
    const nameless = { ...backup(), modules: backup().modules.map((m) => ({ ...m, name: undefined })) };
    expect(restoreBackup(nameless, name(['', 'Fuse box']), FILTERS)).toMatchObject({ names: {}, warnings: [] });
  });

  it('skips module names the controller cannot store', () => {
    const saved = createBackup(MODULES.map((m) => ({ ...m, name: m.address === 3 ? 'Hall, left' : '' })), FILTERS, LAYOUT, new Date());
    const restored = restoreBackup(saved, MODULES, FILTERS);
    expect(restored.names).toEqual({});
    expect(restored.warnings).toEqual(['Module A3 keeps its name: "Hall, left" is not allowed (No commas)']);
  });

  describe('module settings', () => {
    const withOffset = (value: number): ModuleInfo[] => [
      { ...MODULES[0], settingDefs: [{ name: 'TemperatureOffset', unit: 'Celsius', default: 0, min: -5, max: 5, step: 0.5 }], settings: { TemperatureOffset: value } },
      MODULES[1],
    ];
    const saved = (value: number) => {
      const parsed = parseBackup(serializeBackup(createBackup(withOffset(value), FILTERS, LAYOUT, new Date())));
      if (!parsed.ok) throw new Error(parsed.reason);
      return parsed.backup;
    };

    it('restores them, also to the default', () => {
      expect(restoreBackup(saved(-1.5), withOffset(2), FILTERS)).toMatchObject({ moduleSettings: { '3:TemperatureOffset': -1.5 }, warnings: [] });
      expect(restoreBackup(saved(0), withOffset(2), FILTERS)).toMatchObject({ moduleSettings: { '3:TemperatureOffset': 0 }, warnings: [] });
      expect(restoreBackup(saved(2), withOffset(2), FILTERS)).toMatchObject({ moduleSettings: {}, warnings: [] });
    });

    it('leaves them alone when the backup has none', () => {
      expect(restoreBackup(backup(), withOffset(2), FILTERS)).toMatchObject({ moduleSettings: {}, warnings: [] });
    });

    it('reports what the controller cannot store', () => {
      expect(restoreBackup(saved(-1.5), MODULES, FILTERS)).toMatchObject({ moduleSettings: {}, warnings: ['Module A3 has no setting TemperatureOffset, so -1.5 is not restored'] });
      expect(restoreBackup(saved(9), withOffset(2), FILTERS)).toMatchObject({ moduleSettings: {}, warnings: ['Module A3 keeps its TemperatureOffset: 9 is not allowed'] });
    });

    it('refuses damaged ones', () => {
      const json = JSON.parse(serializeBackup(saved(1)));
      json.modules[0].settings = { TemperatureOffset: 'warm' };
      expect(parseBackup(JSON.stringify(json))).toEqual({ ok: false, reason: 'Module 1 in the backup is damaged' });
    });
  });

  describe('IR codes', () => {
    const receiver = (irCodes: Record<number, string>, names: Record<number, string> = {}): ModuleInfo => ({
      id: 'A22',
      type: 'PushButtonWithIr',
      address: 22,
      name: '',
      inputs: [],
      outputs: [...pins('O', 6), ...Object.keys(irCodes).map((o): PinDef => ({ direction: 'O', index: Number(o), name: names[Number(o)] ?? '', valueType: 'DigitalValue' }))],
      irCodes,
    });
    const text = serializeBackup(createBackup([receiver({ 6: 'F8111', 8: 'F8333' }, { 8: 'Mute' })], [], {}, new Date()));
    const saved = () => {
      const parsed = parseBackup(text);
      if (!parsed.ok) throw new Error(parsed.reason);
      return parsed.backup;
    };

    it('are in a backup that an older configurator refuses', () => {
      expect(JSON.parse(text)).toMatchObject({ version: 4, modules: [{ irCodes: { 6: 'F8111', 8: 'F8333' } }] });
      expect(JSON.parse(serializeBackup(createBackup([receiver({})], [], {}, new Date())))).toMatchObject({ version: 1 });
    });

    it('come back on the same outputs, with their names', () => {
      const restored = restoreBackup(saved(), [receiver({})], []);
      expect(restored).toMatchObject({ irCodes: { '22:6': 'F8111', '22:8': 'F8333' }, names: { '22:O8': 'Mute' }, warnings: [] });
    });

    it('only replace what differs, and leave codes that were learned later', () => {
      const restored = restoreBackup(saved(), [receiver({ 6: 'F8111', 8: 'F8555', 9: 'F8777' }, { 8: 'Mute' })], []);
      expect(restored).toMatchObject({ irCodes: { '22:8': 'F8333' }, names: {}, warnings: [] });
    });

    it('are reported when the module cannot have them', () => {
      expect(restoreBackup(saved(), [{ ...receiver({}), irCodes: undefined }], []).warnings).toContain('Module A22 has no IR receiver, so its IR codes are not restored');
      expect(restoreBackup(saved(), [], []).warnings).toEqual(['Module A22 (PushButtonWithIr) is not on this controller: 1 pin name cannot be restored; 2 IR codes cannot be restored']);
    });

    it('are refused when damaged', () => {
      for (const irCodes of [{ 6: 'F80' }, { 6: '' }, { x: 'F8' }, { 6: 5 }, 'F8']) {
        const json = JSON.parse(text);
        json.modules[0].irCodes = irCodes;
        expect(parseBackup(JSON.stringify(json))).toEqual({ ok: false, reason: 'Module 1 in the backup is damaged' });
      }
    });
  });

  it('places the nodes where the backup had them', () => {
    const restored = restoreBackup(backup(), MODULES, FILTERS);
    expect(restored.positions).toEqual({
      [moduleNodeId(3)]: { x: 0, y: 10 },
      [moduleNodeId(5)]: { x: 840, y: 0 },
      [filterNodeId(restored.draft[0].key)]: { x: 420, y: 40 },
    });
  });

  it('reports modules this controller does not have', () => {
    const withoutTeleruptor = MODULES.filter((m) => m.address !== 5);
    const restored = restoreBackup(backup(), withoutTeleruptor, []);

    expect(restored.warnings).toEqual(['Module A5 (Teleruptor) is not on this controller: 1 pin name cannot be restored; Lamp bureau (Light), Garden (Switch) are wired to it']);
    expect(restored.names).toEqual({});
    expect(validateDraft({ draft: restored.draft, modules: withoutTeleruptor, filterTypes: TYPES }).get(restored.draft[1].key)).toEqual([
      'O0 is wired to module A5, which is gone',
    ]);
  });

  it('reports modules of another type and pins they lack', () => {
    const replaced = MODULES.map((m) => (m.address === 3 ? { ...m, type: 'Input', outputs: pins('O', 1) } : m));
    const restored = restoreBackup(backup(), replaced, FILTERS);

    expect(restored.warnings).toEqual([
      'Module A3 is PushButton in the backup, but Input on this controller',
      'Module A3 has no pin O1, so "Living door" is not restored',
    ]);
    expect(restored.names).toEqual({ '3:O0': 'Bureau door' });
  });

  it('skips pin names the controller cannot store', () => {
    const edited: Backup = { ...backup(), modules: [{ address: 5, type: 'Teleruptor', pinNames: { I0: 'Bureau, left' } }] };
    const renamed = MODULES.map((m) => (m.address === 5 ? { ...m, inputs: pins('I', 8, { 0: 'Office' }) } : m));
    const restored = restoreBackup(edited, renamed, FILTERS);

    expect(restored.warnings).toEqual(['Pin I0 of module A5 keeps its name: "Bureau, left" is not allowed (No commas)']);
    expect(restored.names).toEqual({});
  });
});

describe('backupFileName', () => {
  it('names the file after the controller and the day', () => {
    expect(backupFileName('192.168.1.199', new Date(2026, 11, 9, 22, 30))).toBe('domotech-192.168.1.199-2026-12-09.json');
    expect(backupFileName('127.0.0.1:8099', new Date(2026, 0, 2))).toBe('domotech-127.0.0.1-8099-2026-01-02.json');
  });
});

describe('groups', () => {
  const withGroup: FilterConfig[] = [{ ...filter('1a2b3c09', 'Downstairs', 'Group', 'I0=A3:O7'), members: ['1a2b3c03', '1a2b3c01'] }, ...FILTERS];
  const groupBackup = () => createBackup(MODULES, withGroup, {}, new Date('2026-12-09T20:00:00Z'));

  it('refers to the members by position, without ids', () => {
    const text = serializeBackup(groupBackup());
    expect(JSON.parse(text)).toMatchObject({ version: 2, filters: [{ members: [2, 1] }, {}, {}] });
    expect(text).not.toContain('1a2b3c');
    expect(parseBackup(text)).toEqual({ ok: true, backup: groupBackup() });
  });

  it('changes nothing on the controller it was taken from', () => {
    expect(computeChanges(withGroup, restoreBackup(groupBackup(), MODULES, withGroup).draft)).toEqual([]);
  });

  it('finds the members back on another controller', () => {
    const { draft } = restoreBackup(groupBackup(), MODULES, []);
    expect(draft[0].members).toEqual([draft[2].key, draft[1].key]);
  });

  it('refuses members that are not in the backup', () => {
    for (const members of [[3], [-1], ['1'], 1]) {
      const json = JSON.parse(serializeBackup(groupBackup()));
      json.filters[0].members = members;
      expect(parseBackup(JSON.stringify(json))).toEqual({ ok: false, reason: 'Filter 1 in the backup is damaged' });
    }
  });
});

describe('schedules', () => {
  const withSchedule: FilterConfig[] = [{ ...filter('1a2b3c0a', 'Bathroom', 'Climate', 'O0=A5:I3'), schedule: parseSchedule('12345 05:45 Day,12345 08:00 Night')! }, ...FILTERS];
  const scheduleBackup = () => createBackup(MODULES, withSchedule, {}, new Date('2026-12-09T20:00:00Z'));

  it('are in the backup and come back from it', () => {
    const text = serializeBackup(scheduleBackup());
    expect(JSON.parse(text)).toMatchObject({ version: 3, filters: [{ schedule: '12345 05:45 Day,12345 08:00 Night' }, {}, {}] });
    expect(parseBackup(text)).toEqual({ ok: true, backup: scheduleBackup() });
    expect(computeChanges(withSchedule, restoreBackup(scheduleBackup(), MODULES, withSchedule).draft)).toEqual([]);
  });

  it('refuses a damaged one', () => {
    for (const schedule of ['1 25:00 Day', 1, null]) {
      const json = JSON.parse(serializeBackup(scheduleBackup()));
      json.filters[0].schedule = schedule;
      expect(parseBackup(JSON.stringify(json))).toEqual({ ok: false, reason: 'Filter 1 in the backup is damaged' });
    }
  });
});
