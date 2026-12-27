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
  /** Set when it can learn IR codes and has an output for each of them */
  hasIrCodes?: boolean;
}

/** A learned IR code, shared by all modules with an IR receiver */
export interface IrCode {
  number: number;
  /** Empty when the code has no name */
  name: string;
}

/** "I0=A13:O3": filter pin I0 to output 3 of module 13 */
export interface Mapping {
  local: PinRef;
  address: number;
  remote: PinRef;
}

export interface FilterDefinition {
  name: string;
  type: string;
  connections: Mapping[];
  settings: Settings;
  /** Ids of the filters in a group; undefined for filters without members */
  members?: string[];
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

/** NumberOfButtons in the firmware: IR code 1 has the output after them, on every module with an IR receiver */
const FIRST_IR_CODE_OUTPUT = 6;

/** The number of the IR code that sets the pin; undefined for any other pin */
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
      return [{ type, ...parsePins(section), settings: parseSettingDefs(section), ...(memberTypes !== undefined && { memberTypes: parseList(memberTypes) }) }];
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
        ...parsePins(section),
        ...(settingDefs.length > 0 && { settingDefs, settings }),
      }];
    })
    .sort((a, b) => a.address - b.address);
}

/** IrCodes.ini, empty or missing when there are none */
export function parseIrCodesFile(text: string): IrCode[] {
  return parseIni(text)
    .filter((section) => section.name === 'IrCode')
    .flatMap((section) => {
      const number = Number(getValue(section, 'Number'));
      return Number.isInteger(number) ? [{ number, name: getValue(section, 'Name') ?? '' }] : [];
    });
}

export const hasIrCodeOutputs = (module: ModuleInfo): boolean => module.outputs.some((pin) => irCodeNumber(module.type, pin) !== undefined);

/** A module has an output for every IR code that can be learned. This keeps those of the learned ones and names them after their code */
export function withIrCodes(modules: ModuleInfo[], irCodes: IrCode[]): ModuleInfo[] {
  const names = new Map(irCodes.map((code) => [code.number, code.name]));
  return modules.map((module) => {
    if (!hasIrCodeOutputs(module)) return module;
    const outputs = module.outputs.flatMap((pin) => {
      const number = irCodeNumber(module.type, pin);
      if (number === undefined) return [pin];
      const name = names.get(number);
      return name === undefined ? [] : [{ ...pin, name }];
    });
    return { ...module, outputs, hasIrCodes: true };
  });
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
      return [{ id, name, type, connections, settings: parseSettings(getValue(section, 'Settings') ?? ''), ...(members !== undefined && { members: parseList(members) }) }];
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
  return { name: 'Filter', entries };
}

/** What is left out stays as it is; an empty name clears it */
export interface ModuleUpdate {
  name?: string;
  pins: Array<{ pin: PinRef; name: string }>;
  settings?: Settings;
}

export function moduleUpdateToIni({ name, pins, settings }: ModuleUpdate): IniSection {
  const entries: IniSection['entries'] = [];
  if (name !== undefined) entries.push(['Name', name]);
  if (settings) entries.push(['Settings', formatSettings(settings)]);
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

/** The number of the learned IR code; null while the controller waits for one */
export function parseLearnedIrCode(text: string): number | null {
  const match = /Learned IR code (\d+)/i.exec(text);
  return match ? Number(match[1]) : null;
}

export function parseDetectedModules(text: string): number | null {
  const match = /Found\s+(\d+)/i.exec(text);
  return match ? Number(match[1]) : null;
}
