import {
  formatConnections,
  formatSchedule,
  isValidIrCode,
  isValidSetting,
  parseConnections,
  parsePinKey,
  parseSchedule,
  pinKey,
  type FilterConfig,
  type Mapping,
  type ModuleInfo,
  type ScheduleEntry,
  type Settings,
} from '../api/model';
import {
  applyIrCodes,
  filterNodeId,
  findPin,
  moduleNodeId,
  newKey,
  setIrCode,
  setModuleName,
  setModuleSetting,
  setPinName,
  validatePinName,
  type DraftFilter,
  type IrCodesDraft,
  type ModuleSettingsDraft,
  type NameDraft,
} from './draft';
import { filterLayoutKey, moduleLayoutKey, type XY } from './layout';

export const BACKUP_FORMAT = 'domotech-configurator-backup';
export const BACKUP_VERSION = 4;
/** Of backups that an older configurator can still restore, as they do not use what came later */
const BACKUP_VERSION_WITHOUT_IR_CODES = 3;
const BACKUP_VERSION_WITHOUT_SCHEDULES = 2;
const BACKUP_VERSION_WITHOUT_MEMBERS = 1;

export interface BackupModule {
  address: number;
  type: string;
  /** Undefined in a backup taken before modules had names */
  name?: string;
  pinNames: Record<string, string>;
  /** Undefined when the module has none, or in a backup taken before modules had settings */
  settings?: Settings;
  /** The learned IR codes by output. Undefined when there are none, or in a backup taken before it had them */
  irCodes?: Record<number, string>;
  position?: XY;
}

export interface BackupFilter {
  name: string;
  type: string;
  connections: Mapping[];
  settings: Settings;
  /** Positions of the filters in a group in the list of filters, as a backup has no ids */
  members?: number[];
  schedule?: ScheduleEntry[];
  position?: XY;
}

export interface Backup {
  createdAt: string;
  modules: BackupModule[];
  filters: BackupFilter[];
}

export function createBackup(modules: ModuleInfo[], filters: FilterConfig[], layout: Record<string, XY>, createdAt: Date): Backup {
  return {
    createdAt: createdAt.toISOString(),
    modules: modules.map((module) => ({
      address: module.address,
      type: module.type,
      name: module.name,
      pinNames: Object.fromEntries([...module.inputs, ...module.outputs].filter((pin) => pin.name !== '').map((pin) => [pinKey(pin), pin.name])),
      ...(module.settings && { settings: { ...module.settings } }),
      ...(Object.keys(module.irCodes ?? {}).length > 0 && { irCodes: { ...module.irCodes } }),
      position: layout[moduleLayoutKey(module.address)],
    })),
    filters: filters.map((filter) => ({
      name: filter.name,
      type: filter.type,
      connections: [...filter.connections],
      settings: { ...filter.settings },
      ...(filter.members && { members: filter.members.map((id) => filters.findIndex((f) => f.id === id)).filter((index) => index >= 0) }),
      ...(filter.schedule && { schedule: filter.schedule }),
      position: layout[filterLayoutKey(filter.id)],
    })),
  };
}

/** The lowest version that has everything in it */
function versionOf({ modules, filters }: Backup): number {
  if (modules.some((module) => module.irCodes)) return BACKUP_VERSION;
  if (filters.some((filter) => filter.schedule)) return BACKUP_VERSION_WITHOUT_IR_CODES;
  if (filters.some((filter) => filter.members)) return BACKUP_VERSION_WITHOUT_SCHEDULES;
  return BACKUP_VERSION_WITHOUT_MEMBERS;
}

export function serializeBackup(backup: Backup): string {
  const filters = backup.filters.map((filter) => ({
    ...filter,
    connections: formatConnections(filter.connections),
    ...(filter.schedule && { schedule: formatSchedule(filter.schedule) }),
  }));
  return JSON.stringify({ format: BACKUP_FORMAT, version: versionOf(backup), ...backup, filters }, null, 2);
}

export function backupFileName(host: string, date: Date): string {
  const day = [date.getFullYear(), date.getMonth() + 1, date.getDate()].map((n) => String(n).padStart(2, '0')).join('-');
  return `domotech-${host.replace(/[^\w.-]+/g, '-')}-${day}.json`;
}

export type ParsedBackup = { ok: true; backup: Backup } | { ok: false; reason: string };

const isRecord = (value: unknown): value is Record<string, unknown> => typeof value === 'object' && value !== null && !Array.isArray(value);
const isString = (value: unknown): value is string => typeof value === 'string';
const isNumber = (value: unknown): value is number => typeof value === 'number' && Number.isFinite(value);

function readPosition(value: unknown): XY | undefined {
  return isRecord(value) && isNumber(value.x) && isNumber(value.y) ? { x: value.x, y: value.y } : undefined;
}

function readModule(value: unknown): BackupModule | null {
  if (!isRecord(value) || !Number.isInteger(value.address) || !isString(value.type)) return null;

  if (value.name !== undefined && !isString(value.name)) return null;

  const pinNames = value.pinNames ?? {};
  if (!isRecord(pinNames) || Object.entries(pinNames).some(([pin, name]) => !parsePinKey(pin) || !isString(name))) return null;

  const settings = value.settings;
  if (settings !== undefined && !(isRecord(settings) && Object.values(settings).every(isNumber))) return null;

  const irCodes = value.irCodes;
  const isIrCode = ([output, code]: [string, unknown]) => /^\d+$/.test(output) && isString(code) && isValidIrCode(code);
  if (irCodes !== undefined && !(isRecord(irCodes) && Object.entries(irCodes).every(isIrCode))) return null;

  return {
    address: value.address as number,
    type: value.type,
    name: value.name,
    pinNames: pinNames as Record<string, string>,
    ...(settings !== undefined && { settings: settings as Settings }),
    ...(irCodes !== undefined && { irCodes: irCodes as Record<number, string> }),
    position: readPosition(value.position),
  };
}

function readFilter(value: unknown, _index: number, all: unknown[]): BackupFilter | null {
  if (!isRecord(value) || !isString(value.name) || !isString(value.type) || !isString(value.connections)) return null;

  const connections = parseConnections(value.connections);
  const settings = value.settings ?? {};
  if (!connections || !isRecord(settings) || !Object.values(settings).every(isNumber)) return null;

  const members = value.members;
  const isIndex = (index: unknown) => Number.isInteger(index) && (index as number) >= 0 && (index as number) < all.length;
  if (members !== undefined && !(Array.isArray(members) && members.every(isIndex))) return null;

  const schedule = value.schedule === undefined ? undefined : isString(value.schedule) ? parseSchedule(value.schedule) : null;
  if (schedule === null) return null;

  return {
    name: value.name,
    type: value.type,
    connections,
    settings: settings as Settings,
    ...(members !== undefined && { members: members as number[] }),
    ...(schedule && { schedule }),
    position: readPosition(value.position),
  };
}

export function parseBackup(text: string): ParsedBackup {
  const fail = (reason: string): ParsedBackup => ({ ok: false, reason });

  let json: unknown;
  try {
    json = JSON.parse(text);
  } catch {
    return fail('The file is not a configurator backup');
  }

  if (!isRecord(json) || json.format !== BACKUP_FORMAT) return fail('The file is not a configurator backup');
  if (isNumber(json.version) && json.version > BACKUP_VERSION) return fail('The backup comes from a newer version of the configurator');
  if (!Number.isInteger(json.version) || (json.version as number) < BACKUP_VERSION_WITHOUT_MEMBERS || !isString(json.createdAt) || !Array.isArray(json.modules) || !Array.isArray(json.filters)) {
    return fail('The backup is damaged');
  }

  const modules = json.modules.map(readModule);
  const damagedModule = modules.indexOf(null);
  if (damagedModule >= 0) return fail(`Module ${damagedModule + 1} in the backup is damaged`);

  const filters = json.filters.map(readFilter);
  const damagedFilter = filters.indexOf(null);
  if (damagedFilter >= 0) return fail(`Filter ${damagedFilter + 1} in the backup is damaged`);

  return { ok: true, backup: { createdAt: json.createdAt, modules: modules as BackupModule[], filters: filters as BackupFilter[] } };
}

export interface RestoredBackup {
  draft: DraftFilter[];
  names: NameDraft;
  moduleSettings: ModuleSettingsDraft;
  irCodes: IrCodesDraft;
  positions: Record<string, XY>;
  warnings: string[];
}

function restoreFilters(backup: Backup, device: FilterConfig[]): DraftFilter[] {
  const unmatched = [...device];
  const keys = backup.filters.map(() => newKey());
  return backup.filters.map((filter, position) => {
    const index = unmatched.findIndex((original) => original.name === filter.name && original.type === filter.type);
    const original = index >= 0 ? unmatched.splice(index, 1)[0] : undefined;
    return {
      key: keys[position],
      name: filter.name,
      type: filter.type,
      connections: [...filter.connections],
      settings: { ...filter.settings },
      ...(filter.members && { members: filter.members.map((member) => keys[member]) }),
      ...(filter.schedule && { schedule: filter.schedule }),
      deviceId: original?.id,
    };
  });
}

function restoreNames(backup: Backup, modules: ModuleInfo[]): { names: NameDraft; warnings: string[] } {
  let names: NameDraft = {};
  const warnings: string[] = [];

  for (const saved of backup.modules) {
    const module = modules.find((m) => m.address === saved.address);
    if (!module) continue;

    if (module.type !== saved.type) warnings.push(`Module A${module.address} is ${saved.type} in the backup, but ${module.type} on this controller`);

    if (saved.name !== undefined) {
      const problem = validatePinName(saved.name);
      if (problem) warnings.push(`Module A${module.address} keeps its name: "${saved.name}" is not allowed (${problem})`);
      else names = setModuleName(names, modules, module.address, saved.name);
    }

    for (const [key, name] of Object.entries(saved.pinNames)) {
      const pin = parsePinKey(key);
      const problem = validatePinName(name);
      if (!pin || !findPin(module, pin)) warnings.push(`Module A${module.address} has no pin ${key}, so "${name}" is not restored`);
      else if (problem) warnings.push(`Pin ${key} of module A${module.address} keeps its name: "${name}" is not allowed (${problem})`);
    }

    for (const pin of [...module.inputs, ...module.outputs]) {
      const name = saved.pinNames[pinKey(pin)] ?? '';
      if (validatePinName(name) === null) names = setPinName(names, modules, module.address, pin, name);
    }
  }

  return { names, warnings };
}

function restoreModuleSettings(backup: Backup, modules: ModuleInfo[]): { moduleSettings: ModuleSettingsDraft; warnings: string[] } {
  let moduleSettings: ModuleSettingsDraft = {};
  const warnings: string[] = [];

  for (const saved of backup.modules) {
    const module = modules.find((m) => m.address === saved.address);
    if (!module) continue;

    for (const [name, value] of Object.entries(saved.settings ?? {})) {
      const def = module.settingDefs?.find((s) => s.name === name);
      if (def && isValidSetting(def, value)) moduleSettings = setModuleSetting(moduleSettings, modules, module.address, name, value);
      else if (def) warnings.push(`Module A${module.address} keeps its ${name}: ${value} is not allowed`);
      else warnings.push(`Module A${module.address} has no setting ${name}, so ${value} is not restored`);
    }
  }

  return { moduleSettings, warnings };
}

/** Codes that were learned after the backup stay */
function restoreIrCodes(backup: Backup, modules: ModuleInfo[]): { irCodes: IrCodesDraft; warnings: string[] } {
  let irCodes: IrCodesDraft = {};
  const warnings: string[] = [];

  for (const saved of backup.modules) {
    const module = modules.find((m) => m.address === saved.address);
    if (!module || !saved.irCodes) continue;

    if (!module.irCodes) warnings.push(`Module A${module.address} has no IR receiver, so its IR codes are not restored`);
    else for (const [output, code] of Object.entries(saved.irCodes)) irCodes = setIrCode(irCodes, modules, module.address, Number(output), code);
  }

  return { irCodes, warnings };
}

function restorePositions(backup: Backup, draft: DraftFilter[]): Record<string, XY> {
  const positions: Record<string, XY> = {};
  for (const module of backup.modules) {
    if (module.position) positions[moduleNodeId(module.address)] = module.position;
  }
  backup.filters.forEach((filter, index) => {
    if (filter.position) positions[filterNodeId(draft[index].key)] = filter.position;
  });
  return positions;
}

function describeMissingModules(backup: Backup, modules: ModuleInfo[]): string[] {
  const present = new Set(modules.map((m) => m.address));
  const referenced = [...backup.modules.map((m) => m.address), ...backup.filters.flatMap((f) => f.connections.map((c) => c.address))];
  const missing = [...new Set(referenced)].filter((address) => !present.has(address)).sort((a, b) => a - b);

  return missing.map((address) => {
    const saved = backup.modules.find((m) => m.address === address);
    const named = Object.keys(saved?.pinNames ?? {}).length;
    const learned = Object.keys(saved?.irCodes ?? {}).length;
    const wired = backup.filters.filter((f) => f.connections.some((c) => c.address === address)).map((f) => `${f.name} (${f.type})`);

    const consequences = [
      ...(named > 0 ? [`${named} pin name${named === 1 ? '' : 's'} cannot be restored`] : []),
      ...(learned > 0 ? [`${learned} IR code${learned === 1 ? '' : 's'} cannot be restored`] : []),
      ...(wired.length > 0 ? [`${wired.join(', ')} ${wired.length === 1 ? 'is' : 'are'} wired to it`] : []),
    ];
    const module = `Module A${address}${saved ? ` (${saved.name ? `${saved.name}, ` : ''}${saved.type})` : ''} is not on this controller`;
    return consequences.length > 0 ? `${module}: ${consequences.join('; ')}` : module;
  });
}

export function restoreBackup(backup: Backup, modules: ModuleInfo[], device: FilterConfig[]): RestoredBackup {
  const draft = restoreFilters(backup, device);
  const { irCodes, warnings: irCodeWarnings } = restoreIrCodes(backup, modules);
  const { names, warnings } = restoreNames(backup, applyIrCodes(modules, irCodes));
  const settings = restoreModuleSettings(backup, modules);
  return {
    draft,
    names,
    moduleSettings: settings.moduleSettings,
    irCodes,
    positions: restorePositions(backup, draft),
    warnings: [...describeMissingModules(backup, modules), ...warnings, ...settings.warnings, ...irCodeWarnings],
  };
}
