import {
  MAX_MAPPINGS_PER_FILTER,
  formatMapping,
  formatSettings,
  isValidSetting,
  parsePinKey,
  pinKey,
  sameMapping,
  sameSchedule,
  type FilterConfig,
  type FilterDefinition,
  type FilterTypeDef,
  type Mapping,
  type ModuleInfo,
  type PinDef,
  type PinRef,
  type ScheduleEntry,
  type SettingUnit,
  type Settings,
} from '../api/model';
import { validateSchedule } from './schedule';

export interface DraftFilter {
  key: string;
  name: string;
  type: string;
  connections: Mapping[];
  settings: Settings;
  /** Keys of the filters in a group, as these also exist for filters that are not on the controller yet */
  members?: string[];
  schedule?: ScheduleEntry[];
  deviceId?: string;
}

let nextKey = 1;
export const newKey = (): string => `k${Date.now().toString(36)}${(nextKey++).toString(36)}`;

export function draftFromDevice(filters: FilterConfig[]): DraftFilter[] {
  const keys = new Map(filters.map((filter) => [filter.id, newKey()]));
  return filters.map((filter) => ({
    key: keys.get(filter.id)!,
    name: filter.name,
    type: filter.type,
    connections: [...filter.connections],
    settings: { ...filter.settings },
    ...(filter.members && { members: filter.members.flatMap((id) => keys.get(id) ?? []) }),
    ...(filter.schedule && { schedule: filter.schedule }),
    deviceId: filter.id,
  }));
}

export const moduleNodeId = (address: number): string => `m:${address}`;
export const filterNodeId = (key: string): string => `f:${key}`;

export type NodeRef = { kind: 'module'; address: number } | { kind: 'filter'; key: string };

export function parseNodeId(id: string): NodeRef | null {
  if (id.startsWith('m:')) {
    const address = Number(id.slice(2));
    return Number.isInteger(address) ? { kind: 'module', address } : null;
  }
  if (id.startsWith('f:')) return { kind: 'filter', key: id.slice(2) };
  return null;
}

export function findPin(owner: { inputs: PinDef[]; outputs: PinDef[] } | undefined, pin: PinRef): PinDef | undefined {
  return (pin.direction === 'I' ? owner?.inputs : owner?.outputs)?.find((p) => p.index === pin.index);
}

export interface ConnectionRequest {
  source: string;
  sourceHandle: string | null;
  target: string;
  targetHandle: string | null;
}

export interface GraphContext {
  draft: DraftFilter[];
  modules: ModuleInfo[];
  filterTypes: FilterTypeDef[];
}

export type ResolvedConnection = { ok: true; filterKey: string; mapping: Mapping } | { ok: false; reason: string };

export function resolveConnection(connection: ConnectionRequest, context: GraphContext): ResolvedConnection {
  const source = parseNodeId(connection.source);
  const target = parseNodeId(connection.target);
  const sourcePin = connection.sourceHandle ? parsePinKey(connection.sourceHandle) : null;
  const targetPin = connection.targetHandle ? parsePinKey(connection.targetHandle) : null;

  if (!source || !target || !sourcePin || !targetPin) return { ok: false, reason: 'Unknown pin' };
  if (sourcePin.direction !== 'O' || targetPin.direction !== 'I') return { ok: false, reason: 'Wires run from an output to an input' };
  if (source.kind === target.kind) {
    return { ok: false, reason: source.kind === 'module' ? 'Modules are wired through a filter' : 'Filters connect to modules, not to other filters' };
  }

  const filterKey = source.kind === 'filter' ? source.key : (target as { key: string }).key;
  const address = source.kind === 'module' ? source.address : (target as { address: number }).address;
  const filterPin = source.kind === 'filter' ? sourcePin : targetPin;
  const modulePin = source.kind === 'module' ? sourcePin : targetPin;

  const filter = context.draft.find((f) => f.key === filterKey);
  const module = context.modules.find((m) => m.address === address);
  if (!filter || !module) return { ok: false, reason: 'Unknown filter or module' };

  const filterPinDef = findPin(context.filterTypes.find((t) => t.type === filter.type), filterPin);
  const modulePinDef = findPin(module, modulePin);
  if (!filterPinDef || !modulePinDef) return { ok: false, reason: 'Unknown pin' };

  if (filterPinDef.valueType !== modulePinDef.valueType) {
    return { ok: false, reason: `${describeValueType(modulePinDef.valueType)} cannot be wired to ${describeValueType(filterPinDef.valueType)}` };
  }

  return { ok: true, filterKey, mapping: { local: filterPin, address, remote: modulePin } };
}

export function describeValueType(valueType: string): string {
  switch (valueType) {
    case 'DigitalValue': return 'On/off';
    case 'DimmerControlValue': return 'Dimmer level';
    case 'TemperatureValue': return 'Temperature';
    default: return valueType.replace(/Value$/, '');
  }
}

export type ConnectResult = { ok: true; draft: DraftFilter[] } | { ok: false; reason: string };

export function connect(draft: DraftFilter[], filterKey: string, mapping: Mapping): ConnectResult {
  const filter = draft.find((f) => f.key === filterKey);
  if (!filter) return { ok: false, reason: 'Unknown filter' };
  if (filter.connections.some((m) => sameMapping(m, mapping))) return { ok: true, draft };
  if (filter.connections.length >= MAX_MAPPINGS_PER_FILTER) return { ok: false, reason: `A filter holds at most ${MAX_MAPPINGS_PER_FILTER} connections` };

  return { ok: true, draft: draft.map((f) => (f.key === filterKey ? { ...f, connections: [...f.connections, mapping] } : f)) };
}

export function disconnect(draft: DraftFilter[], filterKey: string, mapping: Mapping): DraftFilter[] {
  return draft.map((f) =>
    f.key === filterKey ? { ...f, connections: f.connections.filter((m) => !sameMapping(m, mapping)) } : f,
  );
}

export const possibleMembers = (type: FilterTypeDef | undefined, draft: DraftFilter[]): DraftFilter[] =>
  draft.filter((filter) => type?.memberTypes?.includes(filter.type));

export function setMember(draft: DraftFilter[], groupKey: string, memberKey: string, isMember: boolean): DraftFilter[] {
  return draft.map((filter) => {
    if (filter.key !== groupKey) return filter;
    const others = (filter.members ?? []).filter((key) => key !== memberKey);
    return { ...filter, members: isMember ? [...others, memberKey] : others };
  });
}

/** Takes filters that are gone, or whose type cannot be a member, out of their groups */
export function pruneMembers(draft: DraftFilter[], types: FilterTypeDef[]): DraftFilter[] {
  return draft.map((filter) => {
    const type = types.find((t) => t.type === filter.type);
    if (!filter.members || !type) return filter;

    const possible = new Set(possibleMembers(type, draft).map((f) => f.key));
    const members = filter.members.filter((key) => possible.has(key));
    return members.length === filter.members.length ? filter : { ...filter, members };
  });
}

/** Takes the schedule from filters whose type cannot follow one, as on older firmware */
export const pruneSchedules = (draft: DraftFilter[], types: FilterTypeDef[]): DraftFilter[] =>
  draft.map((filter) => {
    const type = types.find((t) => t.type === filter.type);
    return !filter.schedule || !type || type.scheduleValues ? filter : { ...filter, schedule: undefined };
  });

/** The other filters with a schedule that this one can copy, as it has the same values */
export function scheduleSources(draft: DraftFilter[], filter: DraftFilter, types: FilterTypeDef[]): DraftFilter[] {
  const valuesOf = (f: DraftFilter) => types.find((t) => t.type === f.type)?.scheduleValues?.join();
  return draft
    .filter((f) => f.key !== filter.key && f.schedule?.length && valuesOf(f) === valuesOf(filter))
    .sort((a, b) => a.name.localeCompare(b.name));
}

export const defaultSettings = (type: FilterTypeDef | undefined): Settings =>
  Object.fromEntries((type?.settings ?? []).map((s) => [s.name, s.default]));

/**
 * A filter may be stored by older firmware: settings that did not exist yet get their defaults, like on the controller,
 * and settings that no longer exist are left out
 */
export const withCurrentSettings = <T extends { type: string; settings: Settings }>(filters: T[], types: FilterTypeDef[]): T[] =>
  filters.map((filter) => {
    const type = types.find((t) => t.type === filter.type);
    if (!type) return filter;

    const known = Object.entries(filter.settings).filter(([name]) => type.settings.some((s) => s.name === name));
    return { ...filter, settings: { ...defaultSettings(type), ...Object.fromEntries(known) } };
  });

export function settingValue(filter: DraftFilter, type: FilterTypeDef | undefined, name: string): number | undefined {
  return filter.settings[name] ?? type?.settings.find((s) => s.name === name)?.default;
}

const sameSettings = (a: Settings, b: Settings) =>
  formatSettings(Object.fromEntries(Object.entries(a).sort())) === formatSettings(Object.fromEntries(Object.entries(b).sort()));

export const edgeId = (filterKey: string, mapping: Mapping): string => `${filterKey}|${formatMapping(mapping)}`;

export function parseEdgeId(id: string): { filterKey: string; mapping: Mapping } | null {
  const separator = id.indexOf('|');
  if (separator < 0) return null;
  const match = /^([IO]\d+)=A(\d+):([IO]\d+)$/.exec(id.slice(separator + 1));
  const local = match ? parsePinKey(match[1]) : null;
  const remote = match ? parsePinKey(match[3]) : null;
  if (!match || !local || !remote) return null;
  return { filterKey: id.slice(0, separator), mapping: { local, address: Number(match[2]), remote } };
}

const NAME_PATTERN = /^[^\r\n\t[\];=]+$/;

export function validateName(name: string): string | null {
  const trimmed = name.trim();
  if (trimmed === '') return 'Give the filter a name';
  if (trimmed !== name) return 'No leading or trailing spaces';
  if (trimmed.length > 48) return 'At most 48 characters';
  if (!NAME_PATTERN.test(trimmed)) return 'Avoid [ ] ; = and line breaks';
  return null;
}

export function validateDraft(context: GraphContext): Map<string, string[]> {
  const problems = new Map<string, string[]>();
  const add = (key: string, problem: string) => problems.set(key, [...(problems.get(key) ?? []), problem]);

  // For the user, and to match the filters of a backup by name and type: the controller goes by id
  const hasNamesake = (filter: DraftFilter) => context.draft.some((f) => f.key !== filter.key && f.type === filter.type && f.name === filter.name);

  for (const filter of context.draft) {
    const nameProblem = validateName(filter.name);
    if (nameProblem) add(filter.key, nameProblem);
    if (hasNamesake(filter)) add(filter.key, `Another ${filter.type} filter is also named "${filter.name}"`);

    const type = context.filterTypes.find((t) => t.type === filter.type);
    if (!type) add(filter.key, `The controller does not know the ${filter.type} filter type`);

    if (filter.connections.length === 0) add(filter.key, 'Wire at least one pin; the controller does not store unwired filters');
    if (filter.connections.length > MAX_MAPPINGS_PER_FILTER) add(filter.key, `At most ${MAX_MAPPINGS_PER_FILTER} connections`);

    for (const mapping of filter.connections) {
      const module = context.modules.find((m) => m.address === mapping.address);
      if (!module) add(filter.key, `${pinKey(mapping.local)} is wired to module A${mapping.address}, which is gone`);
      else if (type && !findPin(type, mapping.local)) add(filter.key, `${filter.type} has no pin ${pinKey(mapping.local)}`);
    }

    for (const [name, value] of Object.entries(filter.settings)) {
      const def = type?.settings.find((s) => s.name === name);
      if (type && !def) add(filter.key, `${filter.type} has no setting ${name}`);
      else if (def && !isValidSetting(def, value)) add(filter.key, `${name} must be between ${def.min} and ${def.max}, in steps of ${def.step}`);
    }

    const scheduleProblems = type?.scheduleValues ? validateSchedule(filter.schedule ?? [], type.scheduleValues) : [];
    for (const problem of scheduleProblems) add(filter.key, problem);
  }

  return problems;
}

export type FilterChange =
  | { kind: 'create'; filter: DraftFilter }
  | { kind: 'update'; filter: DraftFilter; original: FilterConfig; details: string[] }
  | { kind: 'remove'; original: FilterConfig };

const connectionSet = (mappings: Mapping[]) => new Set(mappings.map(formatMapping));

/** By id on the controller, or by key when it still has to be created there */
const memberIds = (filter: DraftFilter, draft: DraftFilter[]): Set<string> =>
  new Set((filter.members ?? []).map((key) => draft.find((f) => f.key === key)?.deviceId ?? key));

export function describeUpdate(original: FilterConfig, filter: DraftFilter, draft: DraftFilter[], device: FilterConfig[]): string[] {
  const details: string[] = [];
  if (original.name !== filter.name) details.push(`renamed from "${original.name}"`);

  const compare = (before: Set<string>, after: Set<string>, what: string) => {
    const added = [...after].filter((m) => !before.has(m)).length;
    const removed = [...before].filter((m) => !after.has(m)).length;
    if (added) details.push(`+${added} ${what}${added === 1 ? '' : 's'}`);
    if (removed) details.push(`−${removed} ${what}${removed === 1 ? '' : 's'}`);
  };
  compare(connectionSet(original.connections), connectionSet(filter.connections), 'wire');
  compare(new Set(original.members?.filter((id) => device.some((d) => d.id === id))), memberIds(filter, draft), 'member');
  if (!sameSettings(original.settings, filter.settings)) details.push('settings');
  if (!sameSchedule(original.schedule ?? [], filter.schedule ?? [])) details.push('schedule');
  return details;
}

export function computeChanges(device: FilterConfig[], draft: DraftFilter[]): FilterChange[] {
  const changes: FilterChange[] = [];
  const byId = new Map(device.map((f) => [f.id, f]));
  const kept = new Set<string>();

  for (const filter of draft) {
    const original = filter.deviceId !== undefined ? byId.get(filter.deviceId) : undefined;
    if (!original) {
      changes.push({ kind: 'create', filter });
      continue;
    }

    kept.add(original.id);
    const details = describeUpdate(original, filter, draft, device);
    if (details.length > 0) changes.push({ kind: 'update', filter, original, details });
  }

  for (const original of device) {
    if (!kept.has(original.id)) changes.push({ kind: 'remove', original });
  }

  return changes;
}

export function isMappingApplied(device: FilterConfig[], filter: DraftFilter, mapping: Mapping): boolean {
  const original = filter.deviceId !== undefined ? device.find((f) => f.id === filter.deviceId) : undefined;
  return original !== undefined && original.connections.some((m) => sameMapping(m, mapping));
}

export const toFilterDefinition = (filter: DraftFilter, type: FilterTypeDef | undefined, idOfMember: (key: string) => string): FilterDefinition => ({
  name: filter.name,
  type: filter.type,
  connections: filter.connections,
  settings: filter.settings,
  ...(type?.memberTypes && { members: (filter.members ?? []).map(idOfMember) }),
  ...(type?.scheduleValues && { schedule: filter.schedule ?? [] }),
});

// Only names that differ from the controller: "4" → "Fuse box" for a module, "4:I0" → "Living" for a pin; "" clears a name
export type NameDraft = Record<string, string>;

export const moduleNameKey = (address: number): string => String(address);

export const pinNameKey = (address: number, pin: PinRef): string => `${address}:${pinKey(pin)}`;

// Same rules as IsValidPinName in the firmware, also for the names of modules
export const MAX_PIN_NAME_LENGTH = 32;

export function validatePinName(name: string): string | null {
  if (name.length > MAX_PIN_NAME_LENGTH) return `At most ${MAX_PIN_NAME_LENGTH} characters`;
  if (name !== name.trim()) return 'No leading or trailing spaces';
  if (name.includes(',')) return 'No commas';
  if (/[\x00-\x1f\x7f]/.test(name)) return 'No line breaks or control characters';
  return null;
}

export function applyNames(modules: ModuleInfo[], names: NameDraft): ModuleInfo[] {
  if (Object.keys(names).length === 0) return modules;
  const rename = (address: number) => (pin: PinDef): PinDef => {
    const name = names[pinNameKey(address, pin)];
    return name === undefined ? pin : { ...pin, name };
  };
  return modules.map((module) => ({ ...module, name: names[moduleNameKey(module.address)] ?? module.name, inputs: module.inputs.map(rename(module.address)), outputs: module.outputs.map(rename(module.address)) }));
}

function setName(names: NameDraft, key: string, current: string, name: string): NameDraft {
  const next = { ...names };
  if (name === current) delete next[key];
  else next[key] = name;
  return next;
}

export function setModuleName(names: NameDraft, modules: ModuleInfo[], address: number, name: string): NameDraft {
  return setName(names, moduleNameKey(address), modules.find((m) => m.address === address)?.name ?? '', name);
}

export function setPinName(names: NameDraft, modules: ModuleInfo[], address: number, pin: PinRef, name: string): NameDraft {
  return setName(names, pinNameKey(address, pin), findPin(modules.find((m) => m.address === address), pin)?.name ?? '', name);
}

export function pruneNames(names: NameDraft, modules: ModuleInfo[]): NameDraft {
  const next: NameDraft = {};
  for (const [key, name] of Object.entries(names)) {
    const [address, pin] = key.split(':');
    const module = modules.find((m) => m.address === Number(address));
    const pinRef = pin === undefined ? null : parsePinKey(pin);
    const current = pin === undefined ? module?.name : pinRef ? findPin(module, pinRef)?.name : undefined;
    if (current !== undefined && current !== name) next[key] = name;
  }
  return next;
}

// Only settings that differ from the controller: "11:TemperatureOffset" → -1.5
export type ModuleSettingsDraft = Record<string, number>;

const moduleSettingKey = (address: number, name: string): string => `${address}:${name}`;

export function applyModuleSettings(modules: ModuleInfo[], draft: ModuleSettingsDraft): ModuleInfo[] {
  if (Object.keys(draft).length === 0) return modules;
  return modules.map((module) => {
    if (!module.settings) return module;
    const settings = Object.entries(module.settings).map(([name, value]) => [name, draft[moduleSettingKey(module.address, name)] ?? value]);
    return { ...module, settings: Object.fromEntries(settings) };
  });
}

export function setModuleSetting(draft: ModuleSettingsDraft, modules: ModuleInfo[], address: number, name: string, value: number): ModuleSettingsDraft {
  return pruneModuleSettings({ ...draft, [moduleSettingKey(address, name)]: value }, modules);
}

/** Leaves out what the controller already has or cannot store */
export function pruneModuleSettings(draft: ModuleSettingsDraft, modules: ModuleInfo[]): ModuleSettingsDraft {
  const next: ModuleSettingsDraft = {};
  for (const module of modules) {
    for (const def of module.settingDefs ?? []) {
      const key = moduleSettingKey(module.address, def.name);
      const value = draft[key];
      if (value !== undefined && value !== module.settings?.[def.name] && isValidSetting(def, value)) next[key] = value;
    }
  }
  return next;
}

// Only IR codes that differ from the controller, which come from a backup: "22:6" → "F811…"
export type IrCodesDraft = Record<string, string>;

const irCodeKey = (address: number, output: number): string => `${address}:${output}`;

export interface IrCodeChange {
  output: number;
  code: string;
}

export const draftedIrCodes = (draft: IrCodesDraft, address: number): IrCodeChange[] =>
  Object.entries(draft).flatMap(([key, code]) => {
    const [module, output] = key.split(':').map(Number);
    return module === address ? [{ output, code }] : [];
  });

/** Also adds the pins of codes that the controller does not have yet, so they can be named and wired */
export function applyIrCodes(modules: ModuleInfo[], draft: IrCodesDraft): ModuleInfo[] {
  if (Object.keys(draft).length === 0) return modules;
  return modules.map((module) => {
    const drafted = draftedIrCodes(draft, module.address);
    if (!module.irCodes || drafted.length === 0) return module;

    const added = drafted
      .filter(({ output }) => !module.outputs.some((pin) => pin.index === output))
      .map(({ output }): PinDef => ({ direction: 'O', index: output, name: '', valueType: 'DigitalValue' }));
    return {
      ...module,
      outputs: [...module.outputs, ...added].sort((a, b) => a.index - b.index),
      irCodes: { ...module.irCodes, ...Object.fromEntries(drafted.map(({ output, code }) => [output, code])) },
    };
  });
}

export function setIrCode(draft: IrCodesDraft, modules: ModuleInfo[], address: number, output: number, code: string): IrCodesDraft {
  return pruneIrCodes({ ...draft, [irCodeKey(address, output)]: code }, modules);
}

/** Leaves out what the controller already has or cannot store */
export function pruneIrCodes(draft: IrCodesDraft, modules: ModuleInfo[]): IrCodesDraft {
  const next: IrCodesDraft = {};
  for (const { address, irCodes } of modules) {
    if (!irCodes) continue;
    for (const { output, code } of draftedIrCodes(draft, address)) {
      if (irCodes[output] !== code) next[irCodeKey(address, output)] = code;
    }
  }
  return next;
}

export interface PinRename {
  pin: PinRef;
  from: string;
  to: string;
}

export interface ModuleChange {
  kind: 'module';
  address: number;
  moduleType: string;
  rename?: { from: string; to: string };
  renames: PinRename[];
  settings?: Array<{ name: string; unit: SettingUnit; to: number }>;
  irCodes?: IrCodeChange[];
}

export function computeModuleChanges(modules: ModuleInfo[], names: NameDraft, settingsDraft: ModuleSettingsDraft, irCodesDraft: IrCodesDraft = {}): ModuleChange[] {
  const changedSettings = pruneModuleSettings(settingsDraft, modules);
  const changedIrCodes = pruneIrCodes(irCodesDraft, modules);
  const changes: ModuleChange[] = [];
  for (const module of applyIrCodes(modules, changedIrCodes)) {
    const renames: PinRename[] = [];
    for (const pin of [...module.inputs, ...module.outputs]) {
      const name = names[pinNameKey(module.address, pin)];
      if (name !== undefined && name !== pin.name) renames.push({ pin: { direction: pin.direction, index: pin.index }, from: pin.name, to: name });
    }

    const name = names[moduleNameKey(module.address)];
    const rename = name !== undefined && name !== module.name ? { from: module.name, to: name } : undefined;

    const settings = (module.settingDefs ?? []).flatMap(({ name, unit }) => {
      const to = changedSettings[moduleSettingKey(module.address, name)];
      return to === undefined ? [] : [{ name, unit, to }];
    });

    const irCodes = draftedIrCodes(changedIrCodes, module.address);

    if (rename || renames.length > 0 || settings.length > 0 || irCodes.length > 0) {
      changes.push({ kind: 'module', address: module.address, moduleType: module.type, ...(rename && { rename }), renames, ...(settings.length > 0 && { settings }), ...(irCodes.length > 0 && { irCodes }) });
    }
  }
  return changes;
}

export type Change = ModuleChange | FilterChange;

export function suggestName(type: string, draft: DraftFilter[]): string {
  const taken = new Set(draft.map((f) => f.name));
  for (let n = 1; ; n++) {
    const name = `${type} ${n}`;
    if (!taken.has(name)) return name;
  }
}
