import { describe, expect, it } from 'vitest';

import { parseIni, writeIni } from './ini';
import {
  filterToIni,
  formatConnections,
  formatSettings,
  isValidSetting,
  parseConnections,
  parseDetectedModules,
  parseDeviceInfo,
  parseFiltersFile,
  parseKnownFilters,
  moduleUpdateToIni,
  irCodeNumber,
  parseLearnedOutput,
  parseModuleDescriptors,
  parseModuleScans,
  parseScanHistory,
  parseSchedule,
  parseSettings,
  validatePassword,
} from './model';

// Captured from the controller
const KNOWN_FILTERS = `[Filter]
Type=Switch
Input.0=Toggle,DigitalValue
Input.1=Feedback,DigitalValue
Output.0=Control,DigitalValue
Output.1=Feedback,DigitalValue

[Filter]
Type=Dimmer
Input.0=Toggle,DigitalValue
Output.0=Control,DimmerControlValue
Output.1=Feedback,DigitalValue

[Filter]
Type=Climate
`;

const INFO = `Domotech CTRL

Version: 1.0
Partition: app1
Free memory: 176856 bytes
Wifi RSSI: -77dBm, quality: 46%
MQTT: connected for 25m 25s
API password: not set
Current time: 2026-12-08 19:33:07`;

describe('ini', () => {
  it('keeps repeated sections in order and splits on the first =', () => {
    const sections = parseIni('[Filter]\nId=Lamp bureau\nConnections=I0=A3:O1\n\n[Filter]\nId=Other\n');
    expect(sections).toEqual([
      { name: 'Filter', entries: [['Id', 'Lamp bureau'], ['Connections', 'I0=A3:O1']] },
      { name: 'Filter', entries: [['Id', 'Other']] },
    ]);
  });

  it('ignores comments, blank lines, CRLF and keys outside a section', () => {
    expect(parseIni('orphan=1\r\n; comment\r\n[A]\r\nk = v \r\n')).toEqual([{ name: 'A', entries: [['k', 'v']] }]);
  });

  it('writes what the firmware writes', () => {
    expect(writeIni([{ name: 'Filter', entries: [['Id', 'x'], ['Type', 'Light']] }])).toBe('[Filter]\nId=x\nType=Light\n');
  });
});

describe('connections', () => {
  it('parses the firmware grammar', () => {
    expect(parseConnections('I0=A13:O3,O0=A12:I1')).toEqual([
      { local: { direction: 'I', index: 0 }, address: 13, remote: { direction: 'O', index: 3 } },
      { local: { direction: 'O', index: 0 }, address: 12, remote: { direction: 'I', index: 1 } },
    ]);
  });

  it('round-trips', () => {
    const text = 'I0=A3:O0,O0=A5:I0,I1=A5:O0';
    expect(formatConnections(parseConnections(text)!)).toBe(text);
  });

  it('tolerates spaces like the firmware parser', () => {
    expect(parseConnections(' I0 = A3 : O1 ')).toHaveLength(1);
  });

  it('rejects malformed input', () => {
    expect(parseConnections('I0=3:O1')).toBeNull();
    expect(parseConnections('X0=A3:O1')).toBeNull();
    expect(parseConnections('I0=A3:O1,')).toBeNull();
  });

  it('treats empty as no connections', () => {
    expect(parseConnections('')).toEqual([]);
  });
});

describe('known filters', () => {
  it('parses pins with names and value types', () => {
    const types = parseKnownFilters(KNOWN_FILTERS);
    expect(types.map((t) => t.type)).toEqual(['Switch', 'Dimmer', 'Climate']);
    expect(types[1].outputs).toEqual([
      { direction: 'O', index: 0, name: 'Control', valueType: 'DimmerControlValue' },
      { direction: 'O', index: 1, name: 'Feedback', valueType: 'DigitalValue' },
    ]);
    expect(types[2]).toEqual({ type: 'Climate', inputs: [], outputs: [], settings: [] });
  });

  it('parses setting definitions', () => {
    const [type] = parseKnownFilters(
      '[Filter]\nType=HeatingSource\nInput.0=Demand1,DigitalValue\nSetting.StartDelay=Seconds,120,0,1800,1\nSetting.Broken=Seconds,x\n',
    );
    expect(type.settings).toEqual([{ name: 'StartDelay', unit: 'Seconds', default: 120, min: 0, max: 1800, step: 1 }]);
  });
});

describe('settings', () => {
  it('round-trips the firmware format', () => {
    expect(parseSettings('DayTemperature:21.5, NightTemperature:17')).toEqual({ DayTemperature: 21.5, NightTemperature: 17 });
    expect(formatSettings({ DayTemperature: 21.5, NightTemperature: 17 })).toBe('DayTemperature:21.5,NightTemperature:17');
  });

  it('skips what does not parse', () => {
    expect(parseSettings('A:1,B,C:,D:x,:5')).toEqual({ A: 1 });
    expect(parseSettings('')).toEqual({});
  });

  it('checks range and step', () => {
    const def = { name: 'Day', unit: 'Celsius', default: 21, min: 5, max: 30, step: 0.5 };
    expect(isValidSetting(def, 21.5)).toBe(true);
    expect(isValidSetting(def, 21.3)).toBe(false);
    expect(isValidSetting(def, 31)).toBe(false);
    expect(isValidSetting(def, Number.NaN)).toBe(false);
  });
});

describe('modules', () => {
  it('parses descriptors with unnamed pins', () => {
    const modules = parseModuleDescriptors(
      '[Module]\nId=A5\nType=Teleruptor\nAddress=5\nInput.0=,DigitalValue\nOutput.0=,DigitalValue\n\n[Module]\nId=A3\nType=PushButton\nAddress=3\nOutput.0=,DigitalValue\n',
    );
    expect(modules.map((m) => m.address)).toEqual([3, 5]);
    expect(modules[1].inputs).toEqual([{ direction: 'I', index: 0, name: '', valueType: 'DigitalValue' }]);
  });
});

describe('module and pin names', () => {
  it('reads names from the descriptor', () => {
    const [dimmer] = parseModuleDescriptors('[Module]\nId=A4\nType=Dimmer\nAddress=4\nInput.0=Living,DimmerControlValue\nInput.1=,DimmerControlValue\n');
    expect(dimmer.inputs.map((p) => p.name)).toEqual(['Living', '']);
  });

  it('reads the names of modules', () => {
    const modules = parseModuleDescriptors(
      '[Module]\nId=A4\nType=Dimmer\nAddress=4\nName=Fuse box\n\n[Module]\nId=A5\nType=Dimmer\nAddress=5\nName=\n',
    );
    expect(modules.map((m) => m.name)).toEqual(['Fuse box', '']);
  });

  it('writes the update-module body, with an empty value to clear', () => {
    const pins = [
      { pin: { direction: 'I' as const, index: 0 }, name: 'Living' },
      { pin: { direction: 'O' as const, index: 3 }, name: '' },
    ];
    expect(writeIni([moduleUpdateToIni({ pins })])).toBe('[Module]\nInput.0=Living\nOutput.3=\n');
    expect(writeIni([moduleUpdateToIni({ name: 'Fuse box', pins })])).toBe('[Module]\nName=Fuse box\nInput.0=Living\nOutput.3=\n');
    expect(writeIni([moduleUpdateToIni({ name: '', pins: [] })])).toBe('[Module]\nName=\n');
  });
});

describe('IR codes', () => {
  const descriptor = (type: string, outputs: number) =>
    `[Module]\nId=A22\nType=${type}\nAddress=22\nName=\n${Array.from({ length: outputs }, (_, i) => `Output.${i}=,DigitalValue\n`).join('')}IrCode.6=F8111\nIrCode.8=F8333\n`;
  const parse = (type: string, outputs: number) => {
    const [module] = parseModuleDescriptors(descriptor(type, outputs));
    return { outputs: module.outputs.map((pin) => pin.index), irCodes: module.irCodes };
  };

  it('reads the learned codes and leaves out the outputs without one', () => {
    expect(parse('PushButtonWithIr', 26)).toEqual({ outputs: [0, 1, 2, 3, 4, 5, 6, 8], irCodes: { 6: 'F8111', 8: 'F8333' } });
  });

  it('leaves other modules alone, and firmware that only knows the buttons', () => {
    expect(parse('PushButton', 8)).toEqual({ outputs: [0, 1, 2, 3, 4, 5, 6, 7], irCodes: undefined });
    expect(parse('PushButtonWithIr', 6)).toEqual({ outputs: [0, 1, 2, 3, 4, 5], irCodes: undefined });
  });

  it('numbers the outputs after the six buttons', () => {
    expect(irCodeNumber('PushButtonWithIr', { direction: 'O', index: 5 })).toBeUndefined();
    expect(irCodeNumber('PushButtonWithIr', { direction: 'O', index: 6 })).toBe(1);
    expect(irCodeNumber('PushButton', { direction: 'O', index: 6 })).toBeUndefined();
  });

  it('reads the answer to a request to learn one', () => {
    expect(parseLearnedOutput('Waiting for an IR code')).toBeNull();
    expect(parseLearnedOutput('Learned output 12')).toBe(12);
  });
});

describe('module settings', () => {
  const descriptor = '[Module]\nId=A11\nType=PushButtonWithTemperature\nAddress=11\nName=\nOutput.0=,TemperatureValue\n';

  it('reads their definitions and values from the descriptor', () => {
    const [module] = parseModuleDescriptors(`${descriptor}Setting.TemperatureOffset=Celsius,0,-5,5,0.5\nSettings=TemperatureOffset:-1.5\n`);
    expect(module.settingDefs).toEqual([{ name: 'TemperatureOffset', unit: 'Celsius', default: 0, min: -5, max: 5, step: 0.5 }]);
    expect(module.settings).toEqual({ TemperatureOffset: -1.5 });
  });

  it('has none when the type of module has none', () => {
    const [module] = parseModuleDescriptors(descriptor);
    expect([module.settingDefs, module.settings]).toEqual([undefined, undefined]);
  });

  it('writes them in the update-module body', () => {
    expect(writeIni([moduleUpdateToIni({ name: 'Hall', pins: [], settings: { TemperatureOffset: -1.5 } })])).toBe('[Module]\nName=Hall\nSettings=TemperatureOffset:-1.5\n');
  });
});

describe('filters file', () => {
  it('skips sections the firmware would skip', () => {
    const filters = parseFiltersFile(
      '[Filter]\nId=0000000a\nName=Wouter\nType=Switch\nConnections=I0=A3:O0\n\n[Filter]\nId=0000000b\nName=No connections\nType=Light\nConnections=\n\n[Filter]\nName=No id\nType=Light\nConnections=I0=A3:O1\n',
    );
    expect(filters.map((f) => [f.id, f.name])).toEqual([['0000000a', 'Wouter']]);
  });

  it('serializes a filter for the create and update endpoints, without its id', () => {
    const [filter] = parseFiltersFile('[Filter]\nId=0000000b\nName=Lamp bureau\nType=Light\nConnections=I0=A3:O1,O0=A5:I1\n');
    expect(writeIni([filterToIni(filter)])).toBe('[Filter]\nName=Lamp bureau\nType=Light\nConnections=I0=A3:O1,O0=A5:I1\n');
  });

  it('reads and writes settings', () => {
    const [filter] = parseFiltersFile('[Filter]\nId=0000000c\nName=Heating\nType=HeatingSource\nConnections=I0=A5:O0\nSettings=StartDelay:60,PumpOverrun:300\n');
    expect(filter.settings).toEqual({ StartDelay: 60, PumpOverrun: 300 });
    expect(writeIni([filterToIni(filter)])).toContain('Settings=StartDelay:60,PumpOverrun:300\n');
  });

  it('reads an empty file as no filters', () => {
    expect(parseFiltersFile('')).toEqual([]);
  });
});

describe('device info', () => {
  it('parses every line', () => {
    expect(parseDeviceInfo(INFO)).toEqual({
      raw: INFO,
      title: 'Domotech CTRL',
      version: '1.0',
      partition: 'app1',
      freeMemory: 176856,
      rssi: -77,
      quality: 46,
      mqtt: 'connected for 25m 25s',
      mqttConnected: true,
      passwordSet: false,
      time: '2026-12-08 19:33:07',
    });
  });

  it('reads whether a password is set', () => {
    expect(parseDeviceInfo('Domotech CTRL\n\nVersion: 1.1\nAPI password: set\n').passwordSet).toBe(true);
    expect(parseDeviceInfo('Domotech CTRL\n\nVersion: 1.0\n').passwordSet).toBeUndefined();
  });

  it('copes with missing Wi-Fi and a disconnected MQTT', () => {
    const info = parseDeviceInfo('Domotech CTRL\n\nVersion: 1.1\nMQTT: disconnected for 3s\n');
    expect(info.rssi).toBeUndefined();
    expect(info.mqttConnected).toBe(false);
  });
});

describe('password', () => {
  it('accepts what the controller accepts', () => {
    expect(validatePassword('s3cret')).toBeNull();
    expect(validatePassword('correct horse battery staple')).toBeNull();
    expect(validatePassword('x'.repeat(64))).toBeNull();
  });

  it('refuses what the controller refuses', () => {
    expect(validatePassword('')).not.toBeNull();
    expect(validatePassword('x'.repeat(65))).not.toBeNull();
    expect(validatePassword(' s3cret')).not.toBeNull();
    expect(validatePassword('s3cret ')).not.toBeNull();
    expect(validatePassword('s3\tcret')).not.toBeNull();
    expect(validatePassword('café')).not.toBeNull();
  });
});

describe('the scan history', () => {
  it('has a time for each minute, and zeros for what is left out', () => {
    const text = 'SecondsAgo=5\nScans,Retries,Failures\n6200,2,1\n6190,3\n6180\n';
    expect(parseScanHistory(text, 1_000_000)).toEqual([
      { endedAt: 875_000, scans: 6200, retries: 2, failures: 1 },
      { endedAt: 935_000, scans: 6190, retries: 3, failures: 0 },
      { endedAt: 995_000, scans: 6180, retries: 0, failures: 0 },
    ]);
  });

  it('is empty in the first minute', () => {
    expect(parseScanHistory('SecondsAgo=40\nScans,Retries,Failures\n', 1_000_000)).toEqual([]);
  });
});

describe('the scans per module', () => {
  it('has the counts by address', () => {
    expect(parseModuleScans('Address,Scans,Retries,Failures\n3,750000,12,1\n21,370000,0,0\n')).toEqual([
      { address: 3, scans: 750_000, retries: 12, failures: 1 },
      { address: 21, scans: 370_000, retries: 0, failures: 0 },
    ]);
  });
});

describe('operation results', () => {
  it('reads the counts', () => {
    expect(parseDetectedModules('Found 3 new module(s)')).toBe(3);
  });
});

describe('members of a group', () => {
  it('reads which types can be members', () => {
    const types = parseKnownFilters('[Filter]\nType=Group\nInput.0=Off,DigitalValue\nOutput.0=Any on,DigitalValue\nMembers=Switch,Light,Dimmer\n\n[Filter]\nType=Light\n');
    expect(types[0].memberTypes).toEqual(['Switch', 'Light', 'Dimmer']);
    expect(types[0].outputs[0].name).toBe('Any on');
    expect(types[1].memberTypes).toBeUndefined();
  });

  it('reads and writes the members', () => {
    const [group, light] = parseFiltersFile('[Filter]\nId=1\nName=Downstairs\nType=Group\nConnections=I0=A3:O1\nMembers=2,3\n\n[Filter]\nId=2\nName=Hall\nType=Light\nConnections=I0=A3:O2\n');
    expect(group.members).toEqual(['2', '3']);
    expect(light.members).toBeUndefined();
    expect(writeIni([filterToIni(group)])).toContain('Members=2,3\n');
    expect(writeIni([filterToIni({ ...group, members: [] })])).toContain('Members=\n');
    expect(writeIni([filterToIni(light)])).not.toContain('Members');
  });
});

describe('schedule of a filter', () => {
  it('reads which types can have one', () => {
    const [climate, other] = parseKnownFilters('[Filter]\nType=Climate\nSchedule=Day,Night\n\n[Filter]\nType=Switch\n');
    expect(climate.scheduleValues).toEqual(['Day', 'Night']);
    expect(other.scheduleValues).toBeUndefined();
  });

  it('reads and writes it', () => {
    const read = (schedule: string) => parseFiltersFile(`[Filter]\nId=1\nName=Bathroom\nType=Climate\nConnections=O0=A5:I1\n${schedule}`)[0];
    const bathroom = read('Schedule=12345 05:45 Day,67 08:00 Night\n');
    expect(bathroom.schedule).toEqual([{ days: [1, 2, 3, 4, 5], time: '05:45', value: 'Day' }, { days: [6, 7], time: '08:00', value: 'Night' }]);
    expect(writeIni([filterToIni(bathroom)])).toContain('Schedule=12345 05:45 Day,67 08:00 Night\n');
    expect(writeIni([filterToIni({ ...bathroom, schedule: [] })])).toContain('Schedule=\n');

    expect(read('').schedule).toBeUndefined();
    expect(writeIni([filterToIni(read(''))])).not.toContain('Schedule');
    expect(read('Schedule=12345 25:45 Day\n').schedule).toBeUndefined();
  });

  it('refuses what the firmware refuses', () => {
    for (const text of ['05:45 Day', '8 05:45 Day', '11 05:45 Day', '1 24:00 Day', '1 5:45 Day', '1 05:45', '1 05:45 ', '1 05:45 Day,']) {
      expect(parseSchedule(text), text).toBeNull();
    }
  });
});
