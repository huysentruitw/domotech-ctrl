const FILTER_TYPES = {
  Switch: { inputs: [['Toggle', 'DigitalValue'], ['Feedback', 'DigitalValue'], ['On', 'DigitalValue'], ['Off', 'DigitalValue']], outputs: [['Control', 'DigitalValue'], ['Feedback', 'DigitalValue']] },
  Light: { inputs: [['Toggle', 'DigitalValue'], ['Feedback', 'DigitalValue'], ['On', 'DigitalValue'], ['Off', 'DigitalValue']], outputs: [['Control', 'DigitalValue'], ['Feedback', 'DigitalValue']], settings: [['OnDuration', 'Seconds', 0, 0, 86400, 1]], schedule: ['Enabled', 'Disabled'] },
  Dimmer: {
    inputs: [['Toggle', 'DigitalValue'], ['On', 'DigitalValue'], ['Off', 'DigitalValue']],
    outputs: [['Control', 'DimmerControlValue'], ['Feedback', 'DigitalValue']],
    settings: [['OnDuration', 'Seconds', 0, 0, 86400, 1], ['OnLevel', 'Percent', 0, 0, 100, 1]],
    schedule: ['Enabled', 'Disabled'],
  },
  Shutter: {
    inputs: [['Open', 'DigitalValue'], ['Close', 'DigitalValue'], ['Stop', 'DigitalValue'], ['OpenFeedback', 'DigitalValue'], ['CloseFeedback', 'DigitalValue']],
    outputs: [['Open', 'DigitalValue'], ['Close', 'DigitalValue']],
    settings: [['OpenTime', 'Seconds', 0, 0, 600, 0.5], ['CloseTime', 'Seconds', 0, 0, 600, 0.5]],
  },
  Climate: {
    inputs: [['Temperature', 'TemperatureValue'], ['Day', 'DigitalValue'], ['Night', 'DigitalValue'], ['Off', 'DigitalValue'], ['Auto', 'DigitalValue']],
    outputs: [['Valve', 'DigitalValue']],
    settings: [
      ['DayTemperature', 'Celsius', 21, 5, 30, 0.5],
      ['NightTemperature', 'Celsius', 17, 5, 30, 0.5],
    ],
    schedule: ['Day', 'Night'],
  },
  DigitalPassthrough: { inputs: [['Input', 'DigitalValue']], outputs: [['Output', 'DigitalValue']] },
  HeatingSource: {
    inputs: [1, 2, 3, 4, 5, 6].map((n) => [`Demand${n}`, 'DigitalValue']),
    outputs: [['Boiler', 'DigitalValue'], ['Pump', 'DigitalValue']],
    settings: [
      ['StartDelay', 'Seconds', 120, 0, 1800, 1],
      ['PumpOverrun', 'Seconds', 300, 0, 3600, 1],
    ],
  },
  TemperatureSensor: { inputs: [['Temperature', 'TemperatureValue']], outputs: [] },
  Group: { inputs: [['Off', 'DigitalValue']], outputs: [['Any on', 'DigitalValue']], members: ['Switch', 'Light', 'Dimmer'] },
};

// Null when the text is invalid; settings that are left out get their default
function resolveSettings(definitions = [], text) {
  const values = new Map(definitions.map(([name, , defaultValue]) => [name, defaultValue]));
  for (const entry of text.split(',').filter((e) => e.trim() !== '')) {
    const [name, raw] = entry.split(':').map((part) => part?.trim());
    const definition = definitions.find(([n]) => n === name);
    const value = Number(raw);
    if (!definition || raw === undefined || raw === '' || !Number.isFinite(value)) return null;
    const [, , , min, max, step] = definition;
    const steps = (value - min) / step;
    if (value < min || value > max || Math.abs(steps - Math.round(steps)) > 0.001) return null;
    values.set(name, value);
  }
  return [...values].map(([name, value]) => `${name}:${value}`).join(',');
}

const range = (n, valueType) => Array.from({ length: n }, () => valueType);

const MAX_IR_CODES = 20;

const MODULE_TYPES = {
  PushButton: (data) => ({ inputs: [], outputs: range((data >> 12) & 0xf, 'DigitalValue') }),
  PushButtonWithIr: () => ({ inputs: [], outputs: range(6 + MAX_IR_CODES, 'DigitalValue') }), // 6 buttons, and the IR codes that can be learned
  PushButtonWithTemperature: (data) => ({ inputs: [], outputs: [...range((data >> 12) & 0xf, 'DigitalValue'), 'TemperatureValue'] }),
  Dimmer: () => ({ inputs: range(16, 'DimmerControlValue'), outputs: [] }), // Always 16 channels, like the firmware
  Teleruptor: (data) => ({ inputs: range(data & 0xf, 'DigitalValue'), outputs: range(data & 0xf, 'DigitalValue') }),
  Relais: (data) => ({ inputs: range(data & 0xf, 'DigitalValue'), outputs: range(data & 0xf, 'DigitalValue') }),
  Input: (data) => ({ inputs: [], outputs: range((data >> 12) & 0xf || 8, 'DigitalValue') }),
};

const MODULE_SETTINGS = {
  PushButtonWithTemperature: [['TemperatureOffset', 'Celsius', 0, -5, 5, 0.5]],
};

const SAMPLE_MODULES = [
  { type: 'PushButton', address: 3, data: 0x8000, names: { O0: 'Bureau door', O1: 'Living door' } },
  { type: 'Dimmer', address: 4, data: 0x0000, name: 'Fuse box', names: { I0: 'Living' } },
  { type: 'Teleruptor', address: 5, data: 0x0008, names: { I0: 'Bureau', O0: 'Bureau' } },
  { type: 'PushButtonWithTemperature', address: 11, data: 0x4000 },
  { type: 'Input', address: 54, data: 0x8000 },
];
const UNDETECTED_MODULES = [
  { type: 'Relais', address: 21, data: 0x0004 },
  { type: 'PushButtonWithIr', address: 22, data: 0x0000 },
];

// A module "receives" an IR code at this request to learn one
const REQUESTS_TO_LEARN = 3;

export function createMockController({ restartMs = 2000 } = {}) {
  let modules = structuredClone(SAMPLE_MODULES);
  let filters = [
    { id: '1a2b3c01', name: 'Lamp bureau', type: 'Light', connections: 'I0=A3:O0,O0=A5:I0,I1=A5:O0' },
    { id: '1a2b3c02', name: 'Spots living', type: 'Dimmer', connections: 'I0=A3:O1,O0=A4:I0' },
    { id: '1a2b3c03', name: 'Garden', type: 'Switch', connections: 'I0=A3:O2,O0=A5:I1,I1=A5:O1' },
    {
      id: '1a2b3c04',
      name: 'Office heating',
      type: 'Climate',
      connections: 'I0=A11:O4,I1=A11:O0,I2=A11:O1,I3=A11:O2,O0=A5:I4',
      settings: 'DayTemperature:21,NightTemperature:17',
    },
    { id: '1a2b3c05', name: 'Boiler', type: 'HeatingSource', connections: 'I0=A5:O4,O0=A5:I6,O1=A5:I7', settings: 'StartDelay:120,PumpOverrun:300' },
  ];
  const startedAt = Date.now();
  let password = null;
  let firmwareUpdates = 0;
  let learningRequests = 0;
  let partition = 'app0';
  let restartingUntil = 0;

  const isValidPassword = (candidate) =>
    candidate.length > 0 && candidate.length <= 64 && /^[\x20-\x7e]*$/.test(candidate) && candidate.trim() === candidate;

  function authorizes(headers) {
    if (password === null) return true;
    const authorization = Object.entries(headers).find(([name]) => name.toLowerCase() === 'authorization')?.[1] ?? '';
    const match = /^[ \t]*bearer[ \t]+(.*?)[ \t]*$/i.exec(authorization);
    return match !== null && match[1] === password;
  }

  function generateId() {
    for (;;) {
      const id = Math.floor(Math.random() * 0x100000000).toString(16).padStart(8, '0');
      if (!filters.some((f) => f.id === id)) return id;
    }
  }

  const isValidName = (name) => name.length > 0 && name.length <= 64 && !/[\x00-\x1f]/.test(name);

  const pinsOf = (module) => MODULE_TYPES[module.type]?.(module.data) ?? { inputs: [], outputs: [] };

  // Unlike for a filter, settings that are left out keep their value
  const moduleSettings = (module, changes = '') => resolveSettings(MODULE_SETTINGS[module.type], [module.settings, changes].filter(Boolean).join(','));

  function parseIniSections(text) {
    const sections = [];
    for (const raw of text.split(/\r?\n/)) {
      const line = raw.trim();
      if (!line || line.startsWith(';')) continue;
      if (line.startsWith('[') && line.endsWith(']')) sections.push({ name: line.slice(1, -1), values: {} });
      else if (sections.length && line.includes('=')) {
        const i = line.indexOf('=');
        sections.at(-1).values[line.slice(0, i).trim()] = line.slice(i + 1).trim();
      }
    }
    return sections;
  }

  const parseMembers = (text) => [...new Set(text.split(',').map((id) => id.trim()).filter(Boolean))];

  function validateMembers(typeName, members) {
    const allowed = FILTER_TYPES[typeName].members;
    if (members.length > 0 && !allowed) return 'This type of filter cannot have members';
    const isValid = (id) => filters.some((f) => f.id === id && allowed.includes(f.type));
    return members.every(isValid) ? null : 'A member does not exist or cannot be in a group';
  }

  function validateSchedule(typeName, schedule) {
    if (schedule === '') return null;
    const values = FILTER_TYPES[typeName].schedule;
    if (!values) return 'This type of filter cannot have a schedule';

    const taken = new Set();
    const entries = schedule.split(',');
    const isValid = (entry) => {
      const match = /^([1-7]{1,7}) ((?:[01]\d|2[0-3]):[0-5]\d) (\w+)$/.exec(entry);
      const moments = [...(match?.[1] ?? '')].map((day) => `${day} ${match[2]}`);
      return moments.length > 0 && values.includes(match[3]) && moments.every((moment) => !taken.has(moment) && taken.add(moment));
    };
    return entries.length <= 32 && entries.every(isValid) ? null : 'Invalid schedule';
  }

  const storedIrCodes = (module) => Object.entries(module.irCodes ?? {}).map(([output, code]) => `IrCode.${output}=${code}`);

  function findIrModule(query) {
    if (!query.get('address')) return { error: [400, 'Missing address'] };
    const module = modules.find((m) => m.address === Number(query.get('address')));
    if (!module) return { error: [404, 'Unknown module'] };
    if (module.type !== 'PushButtonWithIr') return { error: [400, 'This module has no IR receiver'] };
    const output = query.get('output') === null ? undefined : Number(query.get('output'));
    if (output !== undefined && !module.irCodes?.[output]) return { error: [400, 'This output has no IR code'] };
    return { module, output };
  }

  function removeFilters(shouldRemove) {
    const removed = new Set(filters.filter(shouldRemove).map((f) => f.id));
    filters = filters
      .filter((f) => !removed.has(f.id))
      .map((f) => (f.members ? { ...f, members: parseMembers(f.members).filter((id) => !removed.has(id)).join(',') } : f));
  }

  function parseMappings(connections) {
    const mappings = [];
    for (const part of connections.split(',')) {
      const match = /^\s*([IO])(\d+)\s*=\s*A(\d+)\s*:\s*([IO])(\d+)\s*$/.exec(part);
      if (!match) return null;
      mappings.push({ local: [match[1], +match[2]], address: +match[3], remote: [match[4], +match[5]] });
    }
    return mappings.length <= 16 ? mappings : null;
  }

  function validateFilter(filter) {
    const type = FILTER_TYPES[filter.type];
    if (!type) return 'Unknown filter type';
    const mappings = parseMappings(filter.connections);
    if (!mappings) return 'Failed to parse connections';

    const wires = new Set();
    for (const [i, m] of mappings.entries()) {
      if (m.local[0] === m.remote[0]) return `Pin directions mismatch at mapping ${i}`;
      const module = modules.find((x) => x.address === m.address);
      if (!module) return `Unknown remote module at mapping ${i}`;
      const localType = (m.local[0] === 'I' ? type.inputs : type.outputs)[m.local[1]]?.[1];
      if (!localType) return `Local pin index out of range at mapping ${i}`;
      const pins = pinsOf(module);
      const remoteType = (m.remote[0] === 'I' ? pins.inputs : pins.outputs)[m.remote[1]];
      if (!remoteType) return `Remote pin index out of range at mapping ${i}`;
      if (localType !== remoteType) return `Pin connection failed at mapping ${i}`;
      const wire = `${m.local.join('')}=${m.address}:${m.remote.join('')}`;
      if (wires.has(wire)) return `Pin connection failed at mapping ${i}`;
      wires.add(wire);
    }
    return null;
  }

  const describePins = (lines, inputs, outputs, nameOf) => {
    inputs.forEach((pin, i) => lines.push(`Input.${i}=${nameOf(pin, 'I', i)},${Array.isArray(pin) ? pin[1] : pin}`));
    outputs.forEach((pin, i) => lines.push(`Output.${i}=${nameOf(pin, 'O', i)},${Array.isArray(pin) ? pin[1] : pin}`));
  };

  const describeSettings = (lines, definitions) => {
    for (const [name, unit, ...numbers] of definitions) lines.push(`Setting.${name}=${unit},${numbers.join(',')}`);
  };

  const knownFilters = () =>
    Object.entries(FILTER_TYPES)
      .map(([type, { inputs, outputs, settings = [], members, schedule }]) => {
        const lines = ['[Filter]', `Type=${type}`];
        describePins(lines, inputs, outputs, (pin) => pin[0]);
        describeSettings(lines, settings);
        if (members) lines.push(`Members=${members.join(',')}`);
        if (schedule) lines.push(`Schedule=${schedule.join(',')}`);
        return lines.join('\n') + '\n';
      })
      .join('\n');

  const moduleDescriptors = () =>
    modules
      .map((module) => {
        const { inputs, outputs } = pinsOf(module);
        const lines = ['[Module]', `Id=A${module.address}`, `Type=${module.type}`, `Address=${module.address}`, `Name=${module.name ?? ''}`];
        describePins(lines, inputs, outputs, (_pin, direction, index) => module.names?.[`${direction}${index}`] ?? '');
        describeSettings(lines, MODULE_SETTINGS[module.type] ?? []);
        if (moduleSettings(module)) lines.push(`Settings=${moduleSettings(module)}`);
        lines.push(...storedIrCodes(module));
        return lines.join('\n') + '\n';
      })
      .join('\n');

  const filterFile = () =>
    filters
      .map((f) => `[Filter]\nId=${f.id}\nName=${f.name}\nType=${f.type}\nConnections=${f.connections}\n${f.settings ? `Settings=${f.settings}\n` : ''}${f.members ? `Members=${f.members}\n` : ''}${f.schedule ? `Schedule=${f.schedule}\n` : ''}`)
      .join('\n');
  const modulesFile = () =>
    modules
      .map((m) => {
        const names = Object.entries(m.names ?? {}).map(([pin, name]) => `${pin[0] === 'I' ? 'Input' : 'Output'}.${pin.slice(1)}=${name}\n`);
        const irCodes = storedIrCodes(m).map((line) => `${line}\n`);
        return `[Module]\nType=${m.type}\nAddress=${m.address}\nInitialData=${m.data.toString(16).padStart(4, '0')}\n${m.name ? `Name=${m.name}\n` : ''}${moduleSettings(m) ? `Settings=${moduleSettings(m)}\n` : ''}${irCodes.join('')}${names.join('')}`;
      })
      .join('\n');

  function info() {
    const uptime = Math.floor((Date.now() - startedAt) / 1000);
    const rssi = -60 - Math.floor(Math.random() * 20);
    const now = new Date();
    const pad = (n) => String(n).padStart(2, '0');
    return [
      'Domotech CTRL',
      '',
      `Version: 1.${firmwareUpdates}-mock`,
      `Partition: ${partition}`,
      `Free memory: ${250000 + Math.floor(Math.random() * 8000)} bytes`,
      `Free PSRAM: ${8200000 + Math.floor(Math.random() * 8000)} bytes`,
      `Wifi RSSI: ${rssi}dBm, quality: ${Math.min(100, 2 * (rssi + 100))}%`,
      `MQTT: connected for ${Math.floor(uptime / 60)}m ${uptime % 60}s`,
      `API password: ${password === null ? 'not set' : 'set'}`,
      `Current time: ${now.getFullYear()}-${pad(now.getMonth() + 1)}-${pad(now.getDate())} ${pad(now.getHours())}:${pad(now.getMinutes())}:${pad(now.getSeconds())}`,
    ].join('\n');
  }

  // A day in which one module had a bad connection for a while. Depends on the time only, so a minute keeps its values
  function scanHistory() {
    const seconds = Math.floor(Date.now() / 1000);
    const lastMinute = Math.floor(seconds / 60);
    const random = (seed) => Math.abs(Math.sin(seed) * 10_000) % 1;
    const lines = Array.from({ length: 24 * 60 }, (_, i) => {
      const minutesAgo = 24 * 60 - 1 - i;
      const minute = lastMinute - minutesAgo;
      const isBad = minutesAgo >= 380 && minutesAgo < 425;
      const retries = isBad ? Math.floor(random(minute) * 9) : random(minute) > 0.99 ? 1 : 0;
      const failures = isBad && random(minute + 0.5) > 0.6 ? 2 : 0;
      const scans = 6200 + Math.floor(random(minute + 0.25) * 120) - retries * 40 - failures * 150;
      return `${[scans, retries, failures].join(',').replace(/(,0)+$/, '')}\n`;
    });
    return `SecondsAgo=${seconds % 60}\nScans,Retries,Failures\n${lines.join('')}`;
  }

  // The errors of the history above: nearly all of them come from one module
  function moduleScans() {
    const errors = { 5: [14, 0], 11: [180, 36] };
    const lines = modules.map((m) => {
      const isInput = m.type === 'Input' || m.type.startsWith('PushButton'); // Polled twice as often
      return `${[m.address, isInput ? 750_000 : 375_000, ...(errors[m.address] ?? [0, 0])].join(',')}\n`;
    });
    return `Address,Scans,Retries,Failures\n${lines.join('')}`;
  }

  const routes = {
    'GET /': () => [200, info()],
    'GET /known-filters': () => [200, knownFilters()],
    'GET /configuration/modules': () => [200, moduleDescriptors()],
    'GET /files': () => [200, ['Modules.ini', ...(filters.length ? ['Filter.ini'] : [])].join('\n') + '\n'],
    'GET /diagnostics': () => [200, `Modules not answering: none\n\nLast restart: power on\n\nInternal RAM free: 251648 bytes\nInternal RAM minimum free: 240296 bytes\nInternal RAM largest free block: 155648 bytes\n\nPSRAM free: 8204312 bytes\nPSRAM minimum free: 8190104 bytes\nPSRAM largest free block: 8126464 bytes\n\nTask             Minimum free stack (bytes)\nhttpd            5452\nmock             9999\n`],
    'GET /diagnostics/scanning': () => [200, scanHistory()],
    'GET /diagnostics/scanning/modules': () => [200, moduleScans()],
    'POST /configuration/detect-modules': () => {
      const found = UNDETECTED_MODULES.filter((m) => !modules.some((x) => x.address === m.address));
      modules.push(...structuredClone(found));
      return [200, `Found ${found.length} new module(s)`];
    },
    'POST /configuration/update-module': (query, body) => {
      const address = Number(query.get('address'));
      if (!query.get('address')) return [400, 'Missing address'];
      if (!Number.isInteger(address) || address < 1 || address > 127) return [400, 'Invalid address'];
      const module = modules.find((m) => m.address === address);
      if (!module) return [404, 'Unknown module'];

      const sections = parseIniSections(body).filter((s) => s.name === 'Module');
      if (sections.length !== 1) return [400, 'Expected exactly one [Module] section'];

      const { inputs, outputs } = pinsOf(module);
      const isValidPinName = (name) => name.length <= 32 && !name.includes(',') && !/[\x00-\x1f\x7f]/.test(name);
      let moduleName = module.name;
      let requestedSettings = '';
      const updates = [];
      const irCodes = { ...module.irCodes };
      let irCodeError = null;
      for (const [key, name] of Object.entries(sections[0].values)) {
        if (key === 'Name') {
          if (!isValidPinName(name)) return [400, 'Invalid module name: at most 32 characters, no commas, line breaks or surrounding spaces'];
          moduleName = name;
          continue;
        }
        if (key === 'Settings') {
          requestedSettings = name;
          continue;
        }
        const irCodeOutput = /^IrCode\.(\d{1,3})$/.exec(key)?.[1];
        if (irCodeOutput !== undefined) {
          const isOutput = Number(irCodeOutput) >= 6 && Number(irCodeOutput) < 6 + MAX_IR_CODES;
          if (!isOutput || !/^[1-9A-F]{1,52}$/.test(name)) irCodeError ??= 'Invalid IR code';
          if (module.type !== 'PushButtonWithIr') irCodeError = 'This module has no IR receiver';
          irCodes[Number(irCodeOutput)] = name;
          continue;
        }
        const match = /^(Input|Output)\.(\d{1,3})$/.exec(key);
        if (!match) {
          if (['Address', 'Id', 'Type'].includes(key)) continue;
          return [400, `Unknown key ${key}`];
        }
        const direction = match[1] === 'Input' ? 'I' : 'O';
        if (Number(match[2]) >= (direction === 'I' ? inputs : outputs).length) return [400, 'Pin index out of range'];
        if (!isValidPinName(name)) {
          return [400, 'Invalid pin name: at most 32 characters, no commas, line breaks or surrounding spaces'];
        }
        updates.push([`${direction}${Number(match[2])}`, name]);
      }

      const settings = moduleSettings(module, requestedSettings);
      if (settings === null) return [400, 'Invalid settings'];
      if (irCodeError) return [400, irCodeError];
      if (new Set(Object.values(irCodes)).size < Object.keys(irCodes).length) {
        return [400, 'An IR code is already learned as another output, forget that one first'];
      }

      module.name = moduleName;
      if (Object.keys(irCodes).length > 0) module.irCodes = irCodes;
      module.settings = settings;
      module.names ??= {};
      for (const [pin, name] of updates) {
        if (name) module.names[pin] = name;
        else delete module.names[pin];
      }
      return [200, 'Module updated'];
    },
    'POST /configuration/forget-module': (query) => {
      const address = Number(query.get('address'));
      if (!modules.some((m) => m.address === address)) return [404, 'Unknown module'];
      modules = modules.filter((m) => m.address !== address);
      removeFilters((f) => (parseMappings(f.connections) ?? []).some((m) => m.address === address));
      return [200, 'Module forgotten'];
    },
    'POST /configuration/learn-ir-code': (query) => {
      const { module, output, error } = findIrModule(query);
      if (error) return error;
      const codes = (module.irCodes ??= {});
      const learned = output ?? range(MAX_IR_CODES).map((_, i) => 6 + i).find((free) => !codes[free]);
      if (learned === undefined) return [400, 'This module cannot learn more IR codes, forget one first'];
      if (++learningRequests < REQUESTS_TO_LEARN) return [200, 'Waiting for an IR code'];
      learningRequests = 0;
      codes[learned] = `F8${Array.from({ length: 20 }, () => (Math.random() < 0.5 ? '11' : '13')).join('')}`;
      return [200, `Learned output ${learned}`];
    },
    'POST /configuration/forget-ir-code': (query) => {
      const { module, output, error } = findIrModule(query);
      if (error) return error;
      if (output === undefined) return [400, 'Missing or invalid output'];
      const isWired = filters.some((f) => parseMappings(f.connections).some((m) => m.address === module.address && m.remote.join('') === `O${output}`));
      if (isWired) return [400, 'This IR code is still connected to a filter'];
      delete module.irCodes[output];
      delete module.names?.[`O${output}`];
      return [200, 'IR code forgotten'];
    },
    'POST /configuration/forget-everything': () => {
      modules = [];
      filters = [];
      return [200, 'Forgot all modules and filters'];
    },
    'POST /configuration/filter': (_query, body) => {
      const sections = parseIniSections(body).filter((s) => s.name === 'Filter');
      if (sections.length !== 1) return [400, 'Expected exactly one [Filter] section'];
      const { Name: name = '', Type: type = '', Connections: connections, Settings: requested = '', Members: memberIds = '', Schedule: schedule = '' } = sections[0].values;
      if (!connections) return [400, 'Missing connections'];
      if (!isValidName(name)) return [400, 'Invalid name'];
      const settings = resolveSettings(FILTER_TYPES[type]?.settings, requested);
      if (settings === null) return [400, 'Invalid settings'];
      const members = parseMembers(memberIds);
      const filter = { id: generateId(), name, type, connections, settings, members: members.join(','), schedule };
      const error = validateFilter(filter) ?? validateMembers(type, members) ?? validateSchedule(type, schedule);
      if (error) return [400, error];
      filters.push(filter);
      return [200, filter.id];
    },
    'POST /configuration/update-filter': (query, body) => {
      const id = query.get('id');
      if (!id) return [400, 'Missing id'];
      const index = filters.findIndex((f) => f.id === id);
      if (index < 0) return [404, 'Unknown filter'];
      const sections = parseIniSections(body).filter((s) => s.name === 'Filter');
      if (sections.length !== 1) return [400, 'Expected exactly one [Filter] section'];
      const { Name: name, Type: type, Connections: connections, Settings: requested, Members: memberIds, Schedule: schedule = filters[index].schedule ?? '' } = sections[0].values;
      if (!connections) return [400, 'Missing connections'];
      const existing = filters[index];
      if (type && type !== existing.type) return [400, 'The type of a filter cannot change'];
      const replacementName = name || existing.name;
      if (!isValidName(replacementName)) return [400, 'Invalid name'];
      const settings = requested !== undefined ? resolveSettings(FILTER_TYPES[existing.type].settings, requested) : existing.settings;
      if (settings === null) return [400, 'Invalid settings'];
      const members = parseMembers(memberIds ?? existing.members ?? '');
      const replacement = { id, name: replacementName, type: existing.type, connections, settings, members: members.join(','), schedule };
      const error = validateFilter(replacement) ?? (memberIds === undefined ? null : validateMembers(existing.type, members)) ?? validateSchedule(existing.type, schedule);
      if (error) return [400, error];
      filters[index] = replacement;
      return [200, 'Filter updated'];
    },
    'POST /configuration/remove-filter': (query) => {
      const id = query.get('id');
      if (!id) return [400, 'Missing id'];
      if (!filters.some((f) => f.id === id)) return [404, 'Unknown filter'];
      removeFilters((f) => f.id === id);
      return [200, 'Filter removed'];
    },
    'POST /reset': () => {
      password = null;
      return [200, 'Reset complete! Please reboot the device.'];
    },
    'POST /password': (_query, body) => {
      if (!isValidPassword(body)) return [400, 'Invalid password: 1 to 64 printable ASCII characters, without surrounding spaces'];
      password = body;
      return [200, 'Password set'];
    },
    'POST /firmware': (_query, body) => {
      if (body.length === 0) return [400, 'Missing firmware image'];
      if (typeof body === 'string' || body[0] !== 0xe9) return [400, 'Not an ESP32 app image, pick firmware.bin'];
      firmwareUpdates++;
      partition = partition === 'app0' ? 'app1' : 'app0';
      restartingUntil = Date.now() + restartMs;
      return [200, 'Firmware updated, restarting'];
    },
  };

  const readFile = (pathname) => {
    const name = decodeURIComponent(pathname.slice('/files/'.length));
    return [200, name === 'Modules.ini' ? modulesFile() : name === 'Filter.ini' ? filterFile() : ''];
  };

  return {
    handle(method, path, body = '', headers = {}) {
      if (Date.now() < restartingUntil) return [503, 'Restarting'];
      const url = new URL(path, 'http://mock');
      const key = `${method} ${url.pathname}`;
      const route = method === 'GET' && url.pathname.startsWith('/files/') ? () => readFile(url.pathname) : routes[key];
      if (!route) return [404, 'Nothing matches the given URI'];
      if (key !== 'GET /' && !authorizes(headers)) return [401, 'Missing or wrong password'];
      return route(url.searchParams, body);
    },
    get filters() { return filters; },
    get modules() { return modules; },
  };
}
