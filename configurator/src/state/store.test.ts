// The store against the mock controller: loading, editing on the canvas and applying, end to end except for HTTP.

import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

import { createMockController, type MockController } from '../../mock/controller.mjs';
import { parseConnections } from '../api/model';
import type { DeviceRequest } from '../api/transport';
import { computeChanges, computeModuleChanges, edgeId, filterNodeId, moduleNodeId } from '../domain/draft';

const device = vi.hoisted(() => ({ controller: null as MockController | null, requests: [] as string[] }));

vi.mock('../api/transport', async (importOriginal) => {
  const actual = await importOriginal<typeof import('../api/transport')>();
  const deviceRequest = async (_host: string, path: string, request: DeviceRequest = {}) => {
    const method = request.method ?? 'GET';
    device.requests.push(`${method} ${path}`);
    const [status, text] = device.controller!.handle(method, path, request.body ?? '', actual.headersFor(request));
    return { status, ok: status >= 200 && status < 300, text };
  };
  return {
    ...actual,
    deviceRequest,
    deviceCall: async (host: string, path: string, request?: DeviceRequest) => {
      const response = await deviceRequest(host, path, request);
      if (!response.ok) throw new actual.DeviceError(response.text, response.status);
      return response.text;
    },
  };
});

const { useStore, LEARN_TIMEOUT_MS, RESTART_TIMEOUT_MS } = await import('./store');
const state = () => useStore.getState();
const filterKey = (name: string) => state().draft.find((f) => f.name === name)!.key;
const pendingChanges = () => computeChanges(state().deviceFilters, state().draft);
const deviceFilter = (name: string) => device.controller!.filters.find((f) => f.name === name);

/** Draws a wire like React Flow reports it: from an output handle to an input handle */
function wire(from: [node: string, pin: string], to: [node: string, pin: string]) {
  state().connect({ source: from[0], sourceHandle: from[1], target: to[0], targetHandle: to[1] });
}

beforeEach(async () => {
  device.controller = createMockController();
  device.requests = [];
  useStore.setState({ password: '', passwordRequest: null });
  await state().load();
});

describe('load', () => {
  it('builds a node per module and filter, and a clean draft', () => {
    expect(state().connection).toBe('ready');
    expect(state().nodes.filter((n) => n.type === 'module')).toHaveLength(5);
    expect(state().draft.map((f) => f.name)).toEqual(['Lamp bureau', 'Spots living', 'Garden', 'Office heating', 'Boiler']);
    expect(pendingChanges()).toEqual([]);
  });

  it('reports an unreachable controller', async () => {
    const controller = device.controller!;
    device.controller = { ...controller, handle: () => [500, 'Boom'] } as MockController;
    await state().load();
    expect(state().connection).toBe('error');
    expect(state().loadError).toBe('Boom');
    device.controller = controller;
  });
});

describe('select', () => {
  it('selects one node and nothing else', () => {
    const lamp = state().draft.find((f) => f.name === 'Lamp bureau')!;
    state().select(moduleNodeId(3));
    useStore.setState({ selectedEdgeIds: [edgeId(lamp.key, lamp.connections[0])] });

    state().select(filterNodeId(lamp.key));

    expect(state().nodes.filter((n) => n.selected).map((n) => n.id)).toEqual([filterNodeId(lamp.key)]);
    expect(state().selectedEdgeIds).toEqual([]);
  });
});

describe('apply', () => {
  it('creates, updates and removes', async () => {
    // A new passthrough from button 4 to teleruptor 3
    state().addFilter('DigitalPassthrough', { x: 0, y: 0 });
    const passthrough = state().draft.at(-1)!;
    wire([moduleNodeId(3), 'O3'], [filterNodeId(passthrough.key), 'I0']);
    wire([filterNodeId(passthrough.key), 'O0'], [moduleNodeId(5), 'I2']);
    state().renameFilter(passthrough.key, 'Hall');

    // Lamp bureau moves to button 5, Garden goes
    state().removeMapping(filterKey('Lamp bureau'), parseConnections('I0=A3:O0')![0]);
    wire([moduleNodeId(3), 'O4'], [filterNodeId(filterKey('Lamp bureau')), 'I0']);
    state().removeFilter(filterKey('Garden'));

    expect(pendingChanges().map((c) => c.kind).sort()).toEqual(['create', 'remove', 'update']);
    await state().applyChanges();

    expect(state().applyErrors).toEqual({});
    expect(pendingChanges()).toEqual([]);
    expect(deviceFilter('Hall')).toMatchObject({ name: 'Hall', type: 'DigitalPassthrough', connections: 'I0=A3:O3,O0=A5:I2' });
    expect(passthrough.key).toBe(state().draft.find((f) => f.deviceId === deviceFilter('Hall')!.id)!.key);
    expect(deviceFilter('Lamp bureau')?.connections).toBe('O0=A5:I0,I1=A5:O0,I0=A3:O4');
    expect(deviceFilter('Garden')).toBeUndefined();

    // Removals go first
    const posts = device.requests.filter((r) => r.startsWith('POST'));
    expect(posts[0]).toBe('POST /configuration/remove-filter?id=1a2b3c03');
    expect(posts).toContain('POST /configuration/update-filter?id=1a2b3c01');
  });

  it('applies a rename through the update endpoint', async () => {
    state().renameFilter(filterKey('Spots living'), 'Spots keuken');
    await state().applyChanges();

    expect(deviceFilter('Spots living')).toBeUndefined();
    expect(deviceFilter('Spots keuken')).toMatchObject({ id: '1a2b3c02', type: 'Dimmer' });
    expect(pendingChanges()).toEqual([]);
  });

  it('keeps what failed, with the reason, and applies the rest', async () => {
    // Someone else forgets a module behind our back
    device.controller!.handle('POST', '/configuration/forget-module?address=54');

    state().addFilter('DigitalPassthrough', { x: 0, y: 0 });
    const doomed = state().draft.at(-1)!;
    wire([moduleNodeId(54), 'O0'], [filterNodeId(doomed.key), 'I0']);
    wire([filterNodeId(doomed.key), 'O0'], [moduleNodeId(5), 'I5']);
    state().renameFilter(filterKey('Garden'), 'Tuin');

    await state().applyChanges();

    expect(deviceFilter('Tuin')).toBeDefined();
    expect(state().applyErrors[doomed.key]).toBe('Unknown remote module at mapping 0');
    // The refused filter is still in the draft, still pending
    expect(pendingChanges().map((c) => c.kind)).toEqual(['create']);
  });

  it('refuses to apply an invalid draft', async () => {
    state().addFilter('Light', { x: 0, y: 0 }); // No wires
    await state().applyChanges();
    expect(device.requests.filter((r) => r.startsWith('POST'))).toEqual([]);
  });
});

describe('settings', () => {
  it('applies a changed setting and keeps the others', async () => {
    state().setFilterSetting(filterKey('Office heating'), 'NightTemperature', 16.5);
    expect(pendingChanges()).toEqual([expect.objectContaining({ kind: 'update', details: ['settings'] })]);

    await state().applyChanges();

    expect(state().applyErrors).toEqual({});
    expect(deviceFilter('Office heating')).toMatchObject({ settings: 'DayTemperature:21,NightTemperature:16.5' });
    expect(pendingChanges()).toEqual([]);
  });

  it('refuses to apply an invalid setting', async () => {
    state().setFilterSetting(filterKey('Boiler'), 'StartDelay', 12.5);
    await state().applyChanges();
    expect(device.requests.filter((r) => r.startsWith('POST'))).toEqual([]);
  });

  const moduleOffset = () => state().modules.find((m) => m.address === 11)!.settings;

  it('applies a changed setting of a module, together with its name', async () => {
    state().setModuleSetting(11, 'TemperatureOffset', -1.5);
    state().renameModule(11, 'Hall');
    expect(moduleOffset()).toEqual({ TemperatureOffset: 0 }); // Nothing sent yet

    await state().applyChanges();

    expect(state().applyErrors).toEqual({});
    expect(moduleOffset()).toEqual({ TemperatureOffset: -1.5 });
    expect(state().moduleSettings).toEqual({});
    expect(device.requests.filter((r) => r === 'POST /configuration/update-module?address=11')).toHaveLength(1);

    // Naming it again keeps the setting
    state().renameModule(11, '');
    await state().applyChanges();
    expect(moduleOffset()).toEqual({ TemperatureOffset: -1.5 });
  });

  it('discards a changed setting of a module', async () => {
    state().setModuleSetting(11, 'TemperatureOffset', 2);
    await state().discardChanges();
    expect(state().moduleSettings).toEqual({});
  });

  it('cannot store a setting of a module that is out of range, or that it does not have', () => {
    const update = (address: number, settings: string) => device.controller!.handle('POST', `/configuration/update-module?address=${address}`, `[Module]\nName=X\nSettings=${settings}\n`);
    expect(update(11, 'TemperatureOffset:5.5')).toEqual([400, 'Invalid settings']);
    expect(update(4, 'TemperatureOffset:1')).toEqual([400, 'Invalid settings']);
    expect(device.controller!.handle('GET', '/files/Modules.ini')[1]).not.toContain('Name=X');
  });

  it('gives a new filter the defaults', async () => {
    state().addFilter('HeatingSource', { x: 0, y: 0 });
    const heating = state().draft.at(-1)!;
    wire([moduleNodeId(5), 'O5'], [filterNodeId(heating.key), 'I0']);

    await state().applyChanges();

    expect(deviceFilter(heating.name)?.settings).toBe('StartDelay:120,PumpOverrun:300');
    expect(pendingChanges()).toEqual([]);
  });
});

describe('pin names', () => {
  const I = (index: number) => ({ direction: 'I' as const, index });
  const dimmerPin = (index: number) => state().modules.find((m) => m.address === 4)!.inputs[index];

  it('names, renames and unnames pins on Apply', async () => {
    state().renameModulePin(4, I(0), '');          // Was "Living"
    state().renameModulePin(4, I(1), 'Kitchen');
    state().renameModulePin(3, { direction: 'O', index: 5 }, 'Garage');
    expect(dimmerPin(1).name).toBe(''); // Nothing sent yet

    await state().applyChanges();

    expect(state().applyErrors).toEqual({});
    expect(dimmerPin(0).name).toBe('');
    expect(dimmerPin(1).name).toBe('Kitchen');
    expect(state().names).toEqual({});
    expect(device.requests).toContain('POST /configuration/update-module?address=4');
    // Pin names go before the filter changes
    expect(device.controller!.handle('GET', '/files/Modules.ini')[1]).toContain('Input.1=Kitchen');
  });

  it('refuses names the controller cannot store', () => {
    expect(state().renameModulePin(4, I(1), 'Kitchen, left')).toBe(false);
    expect(state().names).toEqual({});
  });

  it('forgets a rename that is set back', () => {
    state().renameModulePin(4, I(0), 'Dining');
    state().renameModulePin(4, I(0), 'Living');
    expect(state().names).toEqual({});
  });

  it('discards renames with the other changes', async () => {
    state().renameModulePin(4, I(1), 'Kitchen');
    await state().discardChanges();
    expect(state().names).toEqual({});
  });

  it('keeps a rename the controller refused, with the reason', async () => {
    const controller = device.controller!;
    device.controller = {
      ...controller,
      handle: (method, path, body) => (path.startsWith('/configuration/update-module') ? [500, 'Failed to update the modules file'] : controller.handle(method, path, body)),
    } as MockController;

    state().renameModulePin(4, I(1), 'Kitchen');
    await state().applyChanges();

    expect(state().names).toEqual({ '4:I1': 'Kitchen' });
    expect(state().applyErrors['module:4']).toBe('Failed to update the modules file');
    device.controller = controller;
  });
});

describe('module names', () => {
  const module = (address: number) => state().modules.find((m) => m.address === address)!;

  it('names and unnames modules on Apply, together with their pins', async () => {
    state().renameModule(4, ''); // Was "Fuse box"
    state().renameModule(3, 'Hall buttons');
    state().renameModulePin(3, { direction: 'O', index: 5 }, 'Garage');
    expect(module(3).name).toBe(''); // Nothing sent yet

    await state().applyChanges();

    expect(state().applyErrors).toEqual({});
    expect(state().names).toEqual({});
    expect(module(4).name).toBe('');
    expect(module(3).name).toBe('Hall buttons');
    expect(module(3).outputs[5].name).toBe('Garage');
    expect(device.requests.filter((r) => r === 'POST /configuration/update-module?address=3')).toHaveLength(1);
  });

  it('keeps the module name when only a pin is named', async () => {
    state().renameModulePin(4, { direction: 'I', index: 1 }, 'Kitchen');
    await state().applyChanges();
    expect(module(4).name).toBe('Fuse box');
  });

  it('refuses names the controller cannot store', () => {
    expect(state().renameModule(3, 'Hall, left')).toBe(false);
    expect(state().names).toEqual({});
    expect(device.controller!.handle('POST', '/configuration/update-module?address=3', '[Module]\nName=Hall, left\n')[0]).toBe(400);
  });
});

describe('editing', () => {
  it('discards back to the controller state', async () => {
    state().removeFilter(filterKey('Garden'));
    state().addFilter('Light', { x: 0, y: 0 });
    await state().discardChanges();
    expect(pendingChanges()).toEqual([]);
    expect(state().nodes.filter((n) => n.type === 'filter')).toHaveLength(5);
  });

  it('wires several buttons to one light', async () => {
    const light = filterNodeId(filterKey('Lamp bureau'));
    wire([moduleNodeId(3), 'O5'], [light, 'I0']);
    wire([moduleNodeId(11), 'O3'], [light, 'I0']);
    await state().applyChanges();

    expect(state().applyErrors).toEqual({});
    expect(pendingChanges()).toEqual([]);
    expect(deviceFilter('Lamp bureau')!.connections).toBe('I0=A3:O0,O0=A5:I0,I1=A5:O0,I0=A3:O5,I0=A11:O3');
  });

  it('deleting a filter node removes the filter', () => {
    const key = filterKey('Garden');
    const changes = { getByType: (type: string) => (type === 'remove' ? [{ type: 'remove', id: filterNodeId(key) }] : []), applyTo: (nodes: unknown[]) => nodes };
    state().onNodesChange(changes as never);
    expect(state().draft.some((f) => f.key === key)).toBe(false);
  });
});

describe('settings missing on the controller', () => {
  it('shows no changes left after updating a filter stored without them', async () => {
    expect(deviceFilter('Lamp bureau')!.settings).toBeFalsy();
    state().renameFilter(filterKey('Lamp bureau'), 'Lamp keuken');
    await state().applyChanges();

    expect(deviceFilter('Lamp keuken')!.settings).toBe('OnDuration:0');
    expect(pendingChanges()).toEqual([]);
  });

  it('stores a timer', async () => {
    state().setFilterSetting(filterKey('Lamp bureau'), 'OnDuration', 90);
    await state().applyChanges();

    expect(deviceFilter('Lamp bureau')!.settings).toBe('OnDuration:90');
    expect(pendingChanges()).toEqual([]);
  });

  it('goes back to the defaults when a backup does not have them', async () => {
    const backup = JSON.parse(state().exportBackup());
    for (const filter of backup.filters) if (filter.name === 'Lamp bureau') delete filter.settings;
    state().setFilterSetting(filterKey('Lamp bureau'), 'OnDuration', 90);
    await state().applyChanges();

    const restoring = state().importBackup(JSON.stringify(backup));
    state().confirmRequest?.resolve(true);
    await restoring;
    await state().applyChanges();

    expect(deviceFilter('Lamp bureau')!.settings).toBe('OnDuration:0');
    expect(pendingChanges()).toEqual([]);
  });
});

describe('settings that no longer exist', () => {
  it('ignores the timer of a switch stored by older firmware', async () => {
    deviceFilter('Garden')!.settings = 'OnDuration:5';
    await state().load();
    expect(pendingChanges()).toEqual([]);

    state().renameFilter(filterKey('Garden'), 'Tuin');
    await state().applyChanges();

    expect(state().applyErrors).toEqual({});
    expect(deviceFilter('Tuin')).toBeDefined();
    expect(pendingChanges()).toEqual([]);
  });

  it('ignores it in a backup too', async () => {
    const backup = JSON.parse(state().exportBackup());
    for (const filter of backup.filters) if (filter.name === 'Garden') filter.settings = { OnDuration: 5 };

    const restoring = state().importBackup(JSON.stringify(backup));
    state().confirmRequest?.resolve(true);
    await restoring;

    expect(state().draft.find((f) => f.name === 'Garden')!.settings).toEqual({});
    expect(pendingChanges()).toEqual([]);
  });
});

describe('backup', () => {
  const describeChanges = () => [
    ...computeModuleChanges(state().modules, state().names, state().moduleSettings).map((c) => `name pins of A${c.address}`),
    ...pendingChanges().map((c) => `${c.kind} ${c.kind === 'remove' ? c.original.name : c.filter.name}`),
  ];
  const configuration = (controller: MockController) =>
    controller.filters.map((f) => ({ name: f.name, type: f.type, connections: f.connections, settings: f.settings || undefined })).sort((a, b) => a.name.localeCompare(b.name));

  async function restore(text: string, { confirm = true } = {}) {
    const restoring = state().importBackup(text);
    state().confirmRequest?.resolve(confirm);
    await restoring;
  }

  it('restores a backup taken from another controller as unapplied changes that apply cleanly', async () => {
    const original = device.controller!;
    const garden = filterNodeId(filterKey('Garden'));
    useStore.setState({ nodes: state().nodes.map((n) => (n.id === garden ? { ...n, position: { x: 1234, y: 567 } } : n)) });
    const backup = state().exportBackup();
    expect(backup).not.toContain('1a2b3c');

    const other = createMockController();
    other.handle('POST', '/configuration/remove-filter?id=1a2b3c03');
    other.handle('POST', '/configuration/update-filter?id=1a2b3c02', '[Filter]\nName=Spots keuken\nConnections=I0=A3:O1,O0=A4:I0\n');
    other.handle('POST', '/configuration/update-filter?id=1a2b3c04', '[Filter]\nConnections=I0=A11:O4,I1=A11:O0,I2=A11:O1,I3=A11:O2,O0=A5:I4\nSettings=DayTemperature:22\n');
    other.handle('POST', '/configuration/filter', '[Filter]\nName=Hall\nType=DigitalPassthrough\nConnections=I0=A3:O2,O0=A5:I1\n');
    other.handle('POST', '/configuration/update-module?address=4', '[Module]\nInput.0=Dining\n');
    device.controller = other;
    await state().load();

    await restore(backup);

    expect(describeChanges()).toEqual([
      'name pins of A4',
      'create Spots living',
      'create Garden',
      'update Office heating',
      'remove Spots keuken',
      'remove Hall',
    ]);
    expect(state().nodes.find((n) => n.id === filterNodeId(filterKey('Garden')))!.position).toEqual({ x: 1234, y: 567 });

    await state().applyChanges();

    expect(state().applyErrors).toEqual({});
    expect(describeChanges()).toEqual([]);
    // These were stored without settings; creating them again stores the defaults
    const defaults: Record<string, string> = { 'Spots living': 'OnDuration:0,OnLevel:0' };
    expect(configuration(other)).toEqual(configuration(original).map((f) => ({ ...f, settings: defaults[f.name] ?? f.settings })));
    expect(state().modules.find((m) => m.address === 4)!.inputs[0].name).toBe('Living');
  });

  it('leaves the canvas alone when the restore is cancelled', async () => {
    const backup = state().exportBackup();
    state().renameFilter(filterKey('Garden'), 'Tuin');

    await restore(backup, { confirm: false });

    expect(describeChanges()).toEqual(['update Tuin']);
  });

  it('refuses a file that is not a backup', async () => {
    await restore('[Filter]\nName=Lamp bureau\n');

    expect(state().toasts.at(-1)).toMatchObject({ kind: 'error', message: 'The file is not a configurator backup' });
    expect(describeChanges()).toEqual([]);
  });
});

describe('password', () => {
  const protect = (password: string) => device.controller!.handle('POST', '/password', password);
  const statusWith = (password: string) => device.controller!.handle('GET', '/files', '', { Authorization: `Bearer ${password}` })[0];

  it('reports a controller without a password', async () => {
    await state().refreshInfo();
    expect(state().info?.passwordSet).toBe(false);
  });

  it('sets a password, then sends it with every request', async () => {
    await state().refreshInfo();

    const setting = state().changePassword();
    expect(state().passwordRequest).toMatchObject({ title: 'Set a password', isNewPassword: true });
    state().passwordRequest!.resolve('s3cret');
    await setting;

    expect(state().password).toBe('s3cret');
    expect(state().info?.passwordSet).toBe(true);
    expect(device.controller!.handle('GET', '/files')[0]).toBe(401);
    await state().load();
    expect(state().connection).toBe('ready');
  });

  it('asks for the password when the controller refuses, and reloads with it', async () => {
    protect('s3cret');
    await state().load();
    expect(state().connection).toBe('locked');
    expect(state().passwordRequest?.title).toBe('Password required');

    state().passwordRequest!.resolve('s3cret');

    await vi.waitFor(() => expect(state().connection).toBe('ready'));
    expect(state().password).toBe('s3cret');
    expect(state().draft).toHaveLength(5);
  });

  it('asks again when the password is wrong', async () => {
    protect('s3cret');
    await state().load();

    state().passwordRequest!.resolve('guess');

    await vi.waitFor(() => expect(state().passwordRequest?.body).toContain('refused the stored password'));
    expect(state().connection).toBe('locked');
  });

  it('stays locked when asking for the password is cancelled', async () => {
    protect('s3cret');
    await state().load();

    state().passwordRequest!.resolve(null);

    expect(state().passwordRequest).toBeNull();
    expect(state().connection).toBe('locked');
  });

  it('changes the password with the current one', async () => {
    protect('old');
    useStore.setState({ password: 'old' });
    await state().refreshInfo();

    const changing = state().changePassword();
    expect(state().passwordRequest?.title).toBe('Change the password');
    state().passwordRequest!.resolve('new');
    await changing;

    expect(state().password).toBe('new');
    expect(statusWith('old')).toBe(401);
    expect(statusWith('new')).toBe(200);
  });

  it('cannot change the password without the current one', async () => {
    protect('old');

    const changing = state().changePassword();
    state().passwordRequest!.resolve('new');
    await changing;

    expect(statusWith('old')).toBe(200);
    expect(state().password).toBe('');
    expect(state().passwordRequest?.title).toBe('Password required');
  });

  it('forgets the password on a factory reset, which reopens the controller', async () => {
    protect('s3cret');
    useStore.setState({ password: 's3cret' });

    const resetting = state().factoryReset();
    state().confirmRequest!.resolve(true);
    await resetting;

    expect(state().password).toBe('');
    expect(state().info?.passwordSet).toBe(false);
    expect(device.controller!.handle('GET', '/files')[0]).toBe(200);
  });
});

describe('firmware', () => {
  const image = (firstByte = 0xe9) => new File([new Uint8Array([firstByte, 0x07, 0x02, 0x20])], 'firmware.bin');
  const lastToast = () => state().toasts.at(-1);
  const requestsAfterUpload = () => device.requests.slice(device.requests.indexOf('POST /firmware') + 1);

  async function confirmAndRunTheClockUntilDone(operation: Promise<void>, confirmed = true) {
    let settled = false;
    void operation.then(() => (settled = true));
    state().confirmRequest!.resolve(confirmed);
    while (!settled) await vi.advanceTimersByTimeAsync(500);
  }

  beforeEach(async () => {
    vi.useFakeTimers();
    useStore.setState({ toasts: [] });
    await state().refreshInfo();
  });

  afterEach(() => {
    vi.useRealTimers();
  });

  it('uploads the image, waits for the restart and reports the new version', async () => {
    expect(state().info).toMatchObject({ version: '1.0-mock', partition: 'app0' });

    const updating = state().updateFirmware(image());
    expect(state().confirmRequest?.title).toBe('Update the firmware?');
    await confirmAndRunTheClockUntilDone(updating);

    expect(device.requests).toContain('POST /firmware');
    expect(state().info).toMatchObject({ version: '1.1-mock', partition: 'app1' });
    expect(lastToast()).toMatchObject({ kind: 'success', message: 'Firmware updated to version 1.1-mock' });
    expect(state().busy).toBeNull();
    expect(state().firmwareUpdate).toBeUndefined();
    expect(state().connection).toBe('ready');
  });

  it('keeps polling while the controller restarts', async () => {
    device.controller = createMockController({ restartMs: 10_000 });

    const updating = state().updateFirmware(image());
    await confirmAndRunTheClockUntilDone(updating);

    expect(requestsAfterUpload().filter((r) => r === 'GET /').length).toBeGreaterThan(2);
    expect(lastToast()).toMatchObject({ kind: 'success', message: 'Firmware updated to version 1.1-mock' });
  });

  it('reports a rollback when the controller comes back on the same partition', async () => {
    const controller = device.controller!;
    const infoBefore = controller.handle('GET', '/')[1];
    device.controller = {
      ...controller,
      handle: (method, path, body, headers) => (method === 'GET' && path === '/' ? [200, infoBefore] : controller.handle(method, path, body, headers)),
    } as MockController;

    const updating = state().updateFirmware(image());
    await confirmAndRunTheClockUntilDone(updating);

    expect(lastToast()).toMatchObject({ kind: 'error', message: 'The new firmware did not start properly: the controller went back to version 1.0-mock' });
    device.controller = controller;
  });

  it('gives up when the controller does not come back', async () => {
    const controller = device.controller!;
    device.controller = {
      ...controller,
      handle: (method, path, body, headers) => (method === 'GET' && path === '/' ? [503, 'Restarting'] : controller.handle(method, path, body, headers)),
    } as MockController;

    const updating = state().updateFirmware(image());
    await confirmAndRunTheClockUntilDone(updating);

    expect(lastToast()).toMatchObject({ kind: 'error', message: `The controller at ${state().host} did not come back within ${RESTART_TIMEOUT_MS / 60_000} minutes` });
    expect(state().busy).toBeNull();
    device.controller = controller;
  });

  it('shows why the controller refused the image, without waiting for a restart', async () => {
    const updating = state().updateFirmware(image(0x00));
    await confirmAndRunTheClockUntilDone(updating);

    expect(state().toasts.map((t) => t.message)).toEqual(['Not an ESP32 app image, pick firmware.bin']);
    expect(lastToast()?.kind).toBe('error');
    expect(state().info?.version).toBe('1.0-mock');
  });

  it('uploads nothing when not confirmed', async () => {
    const updating = state().updateFirmware(image());
    await confirmAndRunTheClockUntilDone(updating, false);

    expect(device.requests).not.toContain('POST /firmware');
  });

  it('sends the password with the image', async () => {
    device.controller!.handle('POST', '/password', 's3cret');
    useStore.setState({ password: 's3cret' });

    const updating = state().updateFirmware(image());
    await confirmAndRunTheClockUntilDone(updating);

    expect(lastToast()).toMatchObject({ kind: 'success' });
  });
});

describe('groups', () => {
  const addGroup = (...members: string[]) => {
    state().addFilter('Group', { x: 0, y: 0 });
    const { key } = state().draft.at(-1)!;
    state().renameFilter(key, 'Downstairs');
    wire([moduleNodeId(3), 'O7'], [filterNodeId(key), 'I0']);
    wire([filterNodeId(key), 'O0'], [moduleNodeId(5), 'I5']);
    for (const name of members) state().setGroupMember(key, filterKey(name), true);
    return key;
  };
  const memberNames = () => deviceFilter('Downstairs')!.members!.split(',').filter(Boolean).map((id) => device.controller!.filters.find((f) => f.id === id)?.name);

  it('creates a group together with a new light in it', async () => {
    const group = addGroup('Lamp bureau', 'Spots living');
    state().addFilter('Light', { x: 0, y: 0 });
    const light = state().draft.at(-1)!.key;
    state().renameFilter(light, 'Hall');
    wire([filterNodeId(light), 'O0'], [moduleNodeId(5), 'I2']);
    state().setGroupMember(group, light, true);

    await state().applyChanges();

    expect(state().applyErrors).toEqual({});
    expect(memberNames()).toEqual(['Lamp bureau', 'Spots living', 'Hall']);
    expect(pendingChanges()).toEqual([]);
    expect(device.requests.filter((r) => r === 'POST /configuration/filter')).toHaveLength(2);
  });

  it('clears the members', async () => {
    const group = addGroup('Garden');
    await state().applyChanges();
    state().setGroupMember(group, filterKey('Garden'), false);
    await state().applyChanges();

    expect(memberNames()).toEqual([]);
    expect(pendingChanges()).toEqual([]);
  });

  it('takes a removed light out of the group', async () => {
    addGroup('Lamp bureau', 'Garden');
    await state().applyChanges();
    state().removeFilter(filterKey('Garden'));
    await state().applyChanges();

    expect(state().applyErrors).toEqual({});
    expect(memberNames()).toEqual(['Lamp bureau']);
    expect(pendingChanges()).toEqual([]);
  });

  it('does not store a group without a light that could not be created', async () => {
    const group = addGroup('Lamp bureau');
    state().addFilter('Light', { x: 0, y: 0 });
    const light = state().draft.at(-1)!.key;
    state().renameFilter(light, 'Hall');
    wire([moduleNodeId(54), 'O1'], [filterNodeId(light), 'I0']);
    state().setGroupMember(group, light, true);
    device.controller!.handle('POST', '/configuration/forget-module?address=54');

    await state().applyChanges();

    expect(deviceFilter('Downstairs')).toBeUndefined();
    expect(state().applyErrors[group]).toBe('Hall is not on the controller yet');
    expect(state().draft.find((f) => f.key === group)!.members).toHaveLength(2);
  });
});

describe('IR codes', () => {
  const codes = () => device.controller!.modules.find((m) => m.address === 22)!.irCodes ?? {};
  const codePins = () => state().modules.find((m) => m.address === 22)!.outputs.slice(6).map((pin) => [pin.index, pin.name]);
  const learn = async (output?: number) => {
    const learning = state().learnIrCode(22, output);
    await vi.runAllTimersAsync();
    await learning;
  };

  beforeEach(async () => {
    await state().detectModules();
    vi.useFakeTimers();
  });
  afterEach(() => vi.useRealTimers());

  it('waits for a code, which becomes a pin to name and wire like a button', async () => {
    state().renameFilter(filterKey('Garden'), 'Tuin');
    expect(codePins()).toEqual([]);
    await learn();

    expect(device.requests.filter((r) => r === 'POST /configuration/learn-ir-code?address=22')).toHaveLength(3);
    expect(state().learning).toBeNull();
    expect(codePins()).toEqual([[6, '']]);
    expect(filterKey('Tuin')).toBeDefined(); // Unapplied changes stay

    state().renameModulePin(22, { direction: 'O', index: 6 }, 'Mute');
    wire([moduleNodeId(22), 'O6'], [filterNodeId(filterKey('Tuin')), 'I0']);
    await state().applyChanges();
    expect(state().applyErrors).toEqual({});
    expect(codePins()).toEqual([[6, 'Mute']]);
    expect(deviceFilter('Tuin')?.connections).toContain('I0=A22:O6');
  });

  describe('in a backup', () => {
    const restore = async (text: string) => {
      const restoring = state().importBackup(text);
      state().confirmRequest?.resolve(true);
      await restoring;
    };

    /** Of a controller with two codes, of which the second is named and wired */
    const backupWithCodes = async () => {
      await learn();
      await learn();
      state().renameModulePin(22, { direction: 'O', index: 7 }, 'Mute');
      wire([moduleNodeId(22), 'O7'], [filterNodeId(filterKey('Garden')), 'I0']);
      await state().applyChanges();
      return { text: state().exportBackup(), saved: { ...codes() } };
    };

    const replaceController = async () => {
      device.controller = createMockController();
      await state().load();
      await state().detectModules();
    };

    it('go to a new controller, with their names and wires', async () => {
      const { text, saved } = await backupWithCodes();
      await replaceController();
      expect(codes()).toEqual({});

      await restore(text);
      expect(codes()).toEqual({}); // Nothing reaches the controller until Apply
      state().renameModulePin(22, { direction: 'O', index: 6 }, 'Power'); // The pins can be used already

      await state().applyChanges();
      expect(state().applyErrors).toEqual({});
      expect(codes()).toEqual(saved);
      expect(codePins()).toEqual([[6, 'Power'], [7, 'Mute']]);
      expect(deviceFilter('Garden')?.connections).toContain('I0=A22:O7');
      expect(state().irCodes).toEqual({});
      expect(pendingChanges()).toEqual([]);
    });

    it('stay unapplied, with the reason, while another output has the same code', async () => {
      const { text, saved } = await backupWithCodes();
      await replaceController();
      device.controller!.handle('POST', '/configuration/update-module?address=22', `[Module]\nIrCode.9=${saved[6]}\n`);
      await state().load();

      await restore(text);
      await state().applyChanges();
      expect(state().applyErrors).toEqual({ 'module:22': 'An IR code is already learned as another output, forget that one first' });
      expect(codes()).toEqual({ 9: saved[6] });

      await state().forgetIrCode(22, 9);
      await state().applyChanges();
      expect(state().applyErrors).toEqual({});
      expect(codes()).toEqual(saved);
      expect(codePins()).toEqual([[6, ''], [7, 'Mute']]);
    });

    it('are dropped with the other changes', async () => {
      const { text } = await backupWithCodes();
      await replaceController();
      await restore(text);
      await state().discardChanges();
      expect(state().irCodes).toEqual({});
    });
  });

  it('replaces and forgets a code without moving the others', async () => {
    await learn();
    await learn();
    const { 6: first, 7: second } = codes();

    await learn(6);
    expect(codes()[6]).not.toBe(first);
    expect(codes()[7]).toBe(second);

    await state().forgetIrCode(22, 6);
    expect(codePins()).toEqual([[7, '']]);
    expect(codes()).toEqual({ 7: second });

    await learn();
    expect(codePins()).toEqual([[6, ''], [7, '']]);
  });

  it('stops when canceled', async () => {
    const learning = state().learnIrCode(22);
    await vi.advanceTimersByTimeAsync(0);
    state().cancelLearning();
    await vi.runAllTimersAsync();
    await learning;

    expect(device.requests.filter((r) => r.includes('learn-ir-code'))).toHaveLength(1);
    expect(codePins()).toEqual([]);
  });

  it('gives up when no code arrives', async () => {
    const controller = device.controller!;
    device.controller = {
      ...controller,
      handle: (method, path, ...rest) => (path.includes('learn-ir-code') ? [200, 'Waiting for an IR code'] : controller.handle(method, path, ...rest)),
    } as MockController;
    const startedAt = Date.now();
    const learning = state().learnIrCode(22);
    await vi.advanceTimersByTimeAsync(LEARN_TIMEOUT_MS + 1_000);
    await learning;

    expect(state().learning).toBeNull();
    expect(Date.now() - startedAt).toBeLessThanOrEqual(LEARN_TIMEOUT_MS + 1_000);
    expect(codePins()).toEqual([]);
  });

  it('shows why the controller refuses', async () => {
    const learning = state().learnIrCode(3);
    await vi.advanceTimersByTimeAsync(0);
    await learning;
    expect(state().toasts.at(-1)?.message).toBe('This module has no IR receiver');
  });
});

describe('schedules', () => {
  it('stores and clears the schedule of a climate filter', async () => {
    const key = filterKey('Office heating');
    state().setFilterSchedule(key, [{ days: [1, 2, 3, 4, 5], time: '05:45', value: 'Day' }]);
    await state().applyChanges();
    expect(state().applyErrors).toEqual({});
    expect(deviceFilter('Office heating')!.schedule).toBe('12345 05:45 Day');
    expect(pendingChanges()).toEqual([]);

    state().setFilterSchedule(key, []);
    await state().applyChanges();
    expect(deviceFilter('Office heating')!.schedule).toBe('');
    expect(pendingChanges()).toEqual([]);
  });

  it('stores when the on input of a light works', async () => {
    state().setFilterSchedule(filterKey('Lamp bureau'), [{ days: [1], time: '22:00', value: 'Enabled' }, { days: [1], time: '06:30', value: 'Disabled' }]);
    await state().applyChanges();
    expect(state().applyErrors).toEqual({});
    expect(deviceFilter('Lamp bureau')!.schedule).toBe('1 22:00 Enabled,1 06:30 Disabled');
    expect(pendingChanges()).toEqual([]);
  });

  it('does not apply an incomplete one', async () => {
    state().setFilterSchedule(filterKey('Office heating'), [{ days: [], time: '05:45', value: 'Day' }]);
    await state().applyChanges();
    expect(state().toasts.at(-1)).toMatchObject({ kind: 'error', message: 'Fix the highlighted filters first' });
    expect(deviceFilter('Office heating')!.schedule ?? '').toBe('');
  });
});
