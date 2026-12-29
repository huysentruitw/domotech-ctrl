import { getValue, parseIni, type IniSection } from './ini';

export type Direction = 'I' | 'O';
export type ValueType = 'DigitalValue' | 'DimmerControlValue' | 'TemperatureValue' | (string & {});

export interface PinRef {
  direction: Direction;
  index: number;
}

export interface PinDef extends PinRef {
  name: string;
  valueType: ValueType;
}

export type SettingUnit = 'Seconds' | 'Celsius' | 'Percent' | (string & {});

export interface SettingDef {
  name: string;
  unit: SettingUnit;
  default: number;
  min: number;
  max: number;
  step: number;
}

export type Settings = Record<string, number>;

export interface FilterTypeDef {
  type: string;
  inputs: PinDef[];
  outputs: PinDef[];
  settings: SettingDef[];
  /** The types of filters it can have as members; undefined when it cannot have any */
  memberTypes?: string[];
  /** What it can be set to at the times of its schedule; undefined when it cannot follow one */
  scheduleValues?: string[];
}

export interface ModuleInfo {
  id: string;
  type: string;
  address: number;
  /** Empty when the module has no name */
  name: string;
  inputs: PinDef[];
  outputs: PinDef[];
  /** Undefined when this type of module has no settings */
  settingDefs?: SettingDef[];
  settings?: Settings;
  /** The learned IR codes by output; undefined when it cannot learn any. An output for an IR code is only listed when it has one */
  irCodes?: Record<number, string>;
}

/** "I0=A13:O3": filter pin I0 to output 3 of module 13 */
export interface Mapping {
  local: PinRef;
  address: number;
  remote: PinRef;
}

/** From this time on these days, the filter is at this value, like the preset of a room */
export interface ScheduleEntry {
  /** 1 is Monday, 7 is Sunday */
  days: number[];
  /** "05:45" */
  time: string;
  /** One of the schedule values of the filter type */
  value: string;
}

export interface FilterDefinition {
  name: string;
  type: string;
  connections: Mapping[];
  settings: Settings;
  /** Ids of the filters in a group; undefined for filters without members */
  members?: string[];
  /** Undefined for filters without a schedule */
  schedule?: ScheduleEntry[];
}

export interface FilterConfig extends FilterDefinition {
  id: string;
}

export interface DeviceInfo {
  title?: string;
  version?: string;
  partition?: string;
  freeMemory?: number;
  rssi?: number;
  quality?: number;
  mqtt?: string;
  mqttConnected?: boolean;
  time?: string;
  passwordSet?: boolean;
  raw: string;
}

// MaxConnectionsPerFilter in the firmware
export const MAX_MAPPINGS_PER_FILTER = 16;

export const MAX_PASSWORD_LENGTH = 64;

export function validatePassword(password: string): string | null {
  if (password.length === 0) return 'Enter a password';
  if (password.length > MAX_PASSWORD_LENGTH) return `At most ${MAX_PASSWORD_LENGTH} characters`;
  if (/[^\x20-\x7e]/.test(password)) return 'Only printable ASCII characters (no accents or emoji)';
  if (password.trim() !== password) return 'No spaces at the start or end';
  return null;
}

/** One hexadecimal digit per pulse or pause, see IrCode in the firmware */
export const isValidIrCode = (code: string): boolean => /^[1-9A-F]{1,52}$/.test(code);

/** NumberOfButtons in the firmware: the outputs after them are for IR codes */
const FIRST_IR_CODE_OUTPUT = 6;

/** 1 for the first pin after the buttons of a module with an IR receiver; undefined when the pin is not for an IR code */
export const irCodeNumber = (moduleType: string, pin: PinRef): number | undefined =>
  moduleType === 'PushButtonWithIr' && pin.direction === 'O' && pin.index >= FIRST_IR_CODE_OUTPUT ? pin.index - FIRST_IR_CODE_OUTPUT + 1 : undefined;

export const pinKey = (pin: PinRef): string => `${pin.direction}${pin.index}`;

export function parsePinKey(key: string): PinRef | null {
  const match = /^([IO])(\d+)$/.exec(key.trim());
  return match ? { direction: match[1] as Direction, index: Number(match[2]) } : null;
}

export function samePin(a: PinRef, b: PinRef): boolean {
  return a.direction === b.direction && a.index === b.index;
}

export function sameMapping(a: Mapping, b: Mapping): boolean {
  return samePin(a.local, b.local) && a.address === b.address && samePin(a.remote, b.remote);
}

export function formatMapping(mapping: Mapping): string {
  return `${pinKey(mapping.local)}=A${mapping.address}:${pinKey(mapping.remote)}`;
}

export function formatConnections(mappings: Mapping[]): string {
  return mappings.map(formatMapping).join(',');
}

export function parseConnections(text: string): Mapping[] | null {
  if (text.trim() === '') return [];

  const mappings: Mapping[] = [];
  for (const part of text.split(',')) {
    const match = /^\s*([IO])(\d+)\s*=\s*A(\d+)\s*:\s*([IO])(\d+)\s*$/.exec(part);
    if (!match) return null;

    mappings.push({
      local: { direction: match[1] as Direction, index: Number(match[2]) },
      address: Number(match[3]),
      remote: { direction: match[4] as Direction, index: Number(match[5]) },
    });
  }

  return mappings;
}

const formatScheduleEntry = ({ days, time, value }: ScheduleEntry): string => `${[...days].sort().join('')} ${time} ${value}`;

/** "12345 05:45 Day,67 08:00 Day", the format of WeeklySchedule in the firmware */
export const formatSchedule = (schedule: ScheduleEntry[]): string => schedule.map(formatScheduleEntry).join(',');

export function parseSchedule(text: string): ScheduleEntry[] | null {
  if (text.trim() === '') return [];

  const schedule: ScheduleEntry[] = [];
  for (const part of text.split(',')) {
    const match = /^([1-7]{1,7}) ((?:[01]\d|2[0-3]):[0-5]\d) ([A-Za-z]+)$/.exec(part);
    if (!match || new Set(match[1]).size !== match[1].length) return null;
    schedule.push({ days: [...match[1]].map(Number), time: match[2], value: match[3] });
  }
  return schedule;
}

/** The order of the entries has no meaning */
export const sameSchedule = (a: ScheduleEntry[], b: ScheduleEntry[]): boolean =>
  a.map(formatScheduleEntry).sort().join() === b.map(formatScheduleEntry).sort().join();

function parsePins(section: IniSection): { inputs: PinDef[]; outputs: PinDef[] } {
  const inputs: PinDef[] = [];
  const outputs: PinDef[] = [];

  for (const [key, value] of section.entries) {
    const match = /^(Input|Output)\.(\d+)$/.exec(key);
    if (!match) continue;

    const separator = value.lastIndexOf(',');
    const pin: PinDef = {
      direction: match[1] === 'Input' ? 'I' : 'O',
      index: Number(match[2]),
      name: separator >= 0 ? value.slice(0, separator).trim() : '',
      valueType: separator >= 0 ? value.slice(separator + 1).trim() : value.trim(),
    };
    (pin.direction === 'I' ? inputs : outputs).push(pin);
  }

  const byIndex = (a: PinDef, b: PinDef) => a.index - b.index;
  return { inputs: inputs.sort(byIndex), outputs: outputs.sort(byIndex) };
}

/** GET /known-filters */
function parseSettingDefs(section: IniSection): SettingDef[] {
  return section.entries.flatMap(([key, value]) => {
    const match = /^Setting\.(\w+)$/.exec(key);
    const [unit, ...numbers] = value.split(',').map((part) => part.trim());
    const [defaultValue, min, max, step] = numbers.map(Number);
    if (!match || !unit || [defaultValue, min, max, step].some((n) => !Number.isFinite(n))) return [];
    return [{ name: match[1], unit, default: defaultValue, min, max, step }];
  });
}

const parseList = (text: string): string[] => text.split(',').map((part) => part.trim()).filter((part) => part !== '');

export function parseKnownFilters(text: string): FilterTypeDef[] {
  return parseIni(text)
    .filter((section) => section.name === 'Filter')
    .flatMap((section) => {
      const type = getValue(section, 'Type');
      if (!type) return [];

      const memberTypes = getValue(section, 'Members');
      const scheduleValues = getValue(section, 'Schedule');
      return [{
        type,
        ...parsePins(section),
        settings: parseSettingDefs(section),
        ...(memberTypes !== undefined && { memberTypes: parseList(memberTypes) }),
        ...(scheduleValues !== undefined && { scheduleValues: parseList(scheduleValues) }),
      }];
    });
}

export function parseSettings(text: string): Settings {
  const settings: Settings = {};
  for (const entry of text.split(',')) {
    const separator = entry.indexOf(':');
    const value = Number(entry.slice(separator + 1).trim());
    if (separator > 0 && entry.slice(separator + 1).trim() !== '' && Number.isFinite(value)) {
      settings[entry.slice(0, separator).trim()] = value;
    }
  }
  return settings;
}

export function formatSettings(settings: Settings): string {
  return Object.entries(settings)
    .map(([name, value]) => `${name}:${value}`)
    .join(',');
}

export function isValidSetting(def: SettingDef, value: number): boolean {
  if (!Number.isFinite(value) || value < def.min || value > def.max) return false;
  const steps = (value - def.min) / def.step;
  return Math.abs(steps - Math.round(steps)) < 0.001;
}

/** The controller lists an output for every IR code that can be learned, and `IrCode.<output>` for the learned ones */
function parseModulePins(section: IniSection, type: string): Pick<ModuleInfo, 'inputs' | 'outputs' | 'irCodes'> {
  const { inputs, outputs } = parsePins(section);
  const isForIrCode = (pin: PinDef) => irCodeNumber(type, pin) !== undefined;
  if (!outputs.some(isForIrCode)) return { inputs, outputs };

  const irCodes: Record<number, string> = {};
  for (const { index } of outputs.filter(isForIrCode)) {
    const code = getValue(section, `IrCode.${index}`);
    if (code !== undefined) irCodes[index] = code;
  }
  return { inputs, outputs: outputs.filter((pin) => !isForIrCode(pin) || pin.index in irCodes), irCodes };
}

/** GET /configuration/modules */
export function parseModuleDescriptors(text: string): ModuleInfo[] {
  return parseIni(text)
    .filter((section) => section.name === 'Module')
    .flatMap((section) => {
      const address = Number(getValue(section, 'Address'));
      const type = getValue(section, 'Type');
      if (!type || !Number.isInteger(address)) return [];
      const settingDefs = parseSettingDefs(section);
      const settings = { ...Object.fromEntries(settingDefs.map((def) => [def.name, def.default])), ...parseSettings(getValue(section, 'Settings') ?? '') };
      return [{
        id: getValue(section, 'Id') ?? `A${address}`,
        type,
        address,
        name: getValue(section, 'Name') ?? '',
        ...parseModulePins(section, type),
        ...(settingDefs.length > 0 && { settingDefs, settings }),
      }];
    })
    .sort((a, b) => a.address - b.address);
}

/** Filter.ini; skips incomplete sections, like the firmware */
export function parseFiltersFile(text: string): FilterConfig[] {
  return parseIni(text)
    .filter((section) => section.name === 'Filter')
    .flatMap((section) => {
      const id = getValue(section, 'Id');
      const name = getValue(section, 'Name') ?? '';
      const type = getValue(section, 'Type');
      const connections = parseConnections(getValue(section, 'Connections') ?? '');
      if (!id || !type || !connections || connections.length === 0) return [];

      const members = getValue(section, 'Members');
      const schedule = parseSchedule(getValue(section, 'Schedule') ?? '') ?? []; // The firmware ignores an invalid one too
      return [{
        id,
        name,
        type,
        connections,
        settings: parseSettings(getValue(section, 'Settings') ?? ''),
        ...(members !== undefined && { members: parseList(members) }),
        ...(schedule.length > 0 && { schedule }),
      }];
    });
}

export function filterToIni(filter: FilterDefinition): IniSection {
  const entries: IniSection['entries'] = [
    ['Name', filter.name],
    ['Type', filter.type],
    ['Connections', formatConnections(filter.connections)],
  ];
  if (Object.keys(filter.settings).length > 0) entries.push(['Settings', formatSettings(filter.settings)]);
  if (filter.members) entries.push(['Members', filter.members.join(',')]); // Also when empty: without it, a group keeps its members
  if (filter.schedule) entries.push(['Schedule', formatSchedule(filter.schedule)]); // The same goes for a schedule
  return { name: 'Filter', entries };
}

/** What is left out stays as it is; an empty name clears it */
export interface ModuleUpdate {
  name?: string;
  pins: Array<{ pin: PinRef; name: string }>;
  settings?: Settings;
  /** By output; other codes stay */
  irCodes?: Record<number, string>;
}

export function moduleUpdateToIni({ name, pins, settings, irCodes = {} }: ModuleUpdate): IniSection {
  const entries: IniSection['entries'] = [];
  if (name !== undefined) entries.push(['Name', name]);
  if (settings) entries.push(['Settings', formatSettings(settings)]);
  for (const [output, code] of Object.entries(irCodes)) entries.push([`IrCode.${output}`, code]);
  for (const p of pins) entries.push([`${p.pin.direction === 'I' ? 'Input' : 'Output'}.${p.pin.index}`, p.name]);
  return { name: 'Module', entries };
}

/** GET / */
export function parseDeviceInfo(text: string): DeviceInfo {
  const info: DeviceInfo = { raw: text };
  const lines = text.split(/\r?\n/);
  info.title = lines.find((line) => line.trim() !== '' && !line.includes(':'))?.trim();

  for (const line of lines) {
    const separator = line.indexOf(':');
    if (separator < 0) continue;

    const key = line.slice(0, separator).trim().toLowerCase();
    const value = line.slice(separator + 1).trim();

    if (key === 'version') info.version = value;
    else if (key === 'partition') info.partition = value;
    else if (key === 'free memory') info.freeMemory = Number.parseInt(value, 10);
    else if (key === 'current time') info.time = value;
    else if (key === 'api password') info.passwordSet = value.toLowerCase() === 'set';
    else if (key === 'mqtt') {
      info.mqtt = value;
      info.mqttConnected = /^connected\b/i.test(value);
    } else if (key === 'wifi rssi') {
      const match = /(-?\d+)\s*dBm.*?quality:\s*(\d+)\s*%/i.exec(value);
      if (match) {
        info.rssi = Number(match[1]);
        info.quality = Number(match[2]);
      }
    }
  }

  return info;
}

/** The output of the learned IR code; null while the controller waits for one */
export function parseLearnedOutput(text: string): number | null {
  const match = /Learned output (\d+)/i.exec(text);
  return match ? Number(match[1]) : null;
}

export interface ScanCounts {
  /** Polls and commands, answered or not */
  scans: number;
  /** Extra attempts it took before a module answered */
  retries: number;
  /** Scans without an answer, not even after the retries */
  failures: number;
}

export interface ScanMinute extends ScanCounts {
  /** In milliseconds since 1970 */
  endedAt: number;
}

export interface ModuleScans extends ScanCounts {
  address: number;
}

/** One line per minute, without the zeros at the end. The controller tells how long ago the last one ended, as it may not know the time */
export function parseScanHistory(text: string, now: number): ScanMinute[] {
  const lastEndedAt = now - Number(/^SecondsAgo=(\d+)/m.exec(text)?.[1] ?? 0) * 1000;
  const lines = text.split(/\r?\n/).filter((line) => /^\d+(,\d+){0,2}$/.test(line));
  return lines.map((line, i) => {
    const [scans, retries = 0, failures = 0] = line.split(',').map(Number);
    return { endedAt: lastEndedAt - (lines.length - 1 - i) * 60_000, scans, retries, failures };
  });
}

export function parseModuleScans(text: string): ModuleScans[] {
  const lines = text.split(/\r?\n/).filter((line) => /^\d+(,\d+){3}$/.test(line));
  return lines.map((line) => {
    const [address, scans, retries, failures] = line.split(',').map(Number);
    return { address, scans, retries, failures };
  });
}

export function parseDetectedModules(text: string): number | null {
  const match = /Found\s+(\d+)/i.exec(text);
  return match ? Number(match[1]) : null;
}
