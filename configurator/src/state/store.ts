import type { EdgeChangeset, Node, NodeChangeset } from '@xyflow/react';
import { create } from 'zustand';

import { DeviceClient } from '../api/device';
import type { DeviceInfo, FilterConfig, FilterTypeDef, Mapping, ModuleInfo, PinRef } from '../api/model';
import { createBackup, parseBackup, restoreBackup, serializeBackup } from '../domain/backup';
import { DeviceError } from '../api/transport';
import {
  changeType,
  computeChanges,
  computeModuleChanges,
  connect,
  defaultSettings,
  disconnect,
  draftFromDevice,
  filterNodeId,
  moduleNodeId,
  newKey,
  parseEdgeId,
  parseNodeId,
  pruneMembers,
  pruneModuleSettings,
  pruneNames,
  resolveConnection,
  setMember,
  setModuleName,
  setModuleSetting,
  setPinName,
  suggestName,
  toFilterDefinition,
  validateDraft,
  validatePinName,
  withCurrentSettings,
  type Change,
  type ConnectionRequest,
  type DraftFilter,
  type ModuleSettingsDraft,
  type NameDraft,
} from '../domain/draft';
import { autoLayout, filterLayoutKey, moduleLayoutKey, type XY } from '../domain/layout';
import { loadLayout, loadPassword, loadSetting, saveLayout, savePassword, saveSetting } from './persistence';

export type ModuleNode = Node<{ address: number }, 'module'>;
export type FilterNode = Node<{ key: string }, 'filter'>;
export type AppNode = ModuleNode | FilterNode;

export type Theme = 'system' | 'light' | 'dark';

export interface Toast {
  id: number;
  kind: 'success' | 'error' | 'info';
  message: string;
}

export interface ConfirmRequest {
  title: string;
  body: string;
  details?: string[];
  confirmLabel: string;
  danger?: boolean;
  typeToConfirm?: string;
  resolve: (confirmed: boolean) => void;
}

export interface PasswordRequest {
  title: string;
  body: string;
  confirmLabel: string;
  isNewPassword?: boolean;
  resolve: (password: string | null) => void;
}

export interface ApplyProgress {
  done: number;
  total: number;
  current?: string;
}

/** The module that waits for an IR code, and the number when the code replaces another */
export interface IrCodeLearning {
  address: number;
  number?: number;
}

interface State {
  host: string;
  password: string;
  connection: 'idle' | 'loading' | 'ready' | 'locked' | 'error';
  loadError?: string;

  info?: DeviceInfo;
  infoAt?: number;
  online: boolean | null;

  filterTypes: FilterTypeDef[];
  modules: ModuleInfo[];
  deviceFilters: FilterConfig[];

  draft: DraftFilter[];
  names: NameDraft;
  moduleSettings: ModuleSettingsDraft;
  nodes: AppNode[];
  selectedEdgeIds: string[];

  busy: string | null;
  applyProgress?: ApplyProgress;
  firmwareUpdate?: 'uploading' | 'restarting';
  learning: IrCodeLearning | null;
  applyErrors: Record<string, string>;

  toasts: Toast[];
  confirmRequest: ConfirmRequest | null;
  passwordRequest: PasswordRequest | null;
  devicePanelOpen: boolean;
  labelsOpen: boolean;
  labelsAllCaps: boolean;
  theme: Theme;
}

interface Actions {
  setHost(host: string): void;
  load(options?: { keepDraft?: boolean }): Promise<void>;
  refreshInfo(): Promise<void>;

  onNodesChange(changes: NodeChangeset<AppNode>): void;
  onEdgesChange(changes: EdgeChangeset): void;
  connect(connection: ConnectionRequest): void;
  explainRejectedConnection(connection: ConnectionRequest): void;

  addFilter(type: string, position: XY): void;
  renameFilter(key: string, name: string): void;
  changeFilterType(key: string, type: string): void;
  removeFilter(key: string): void;
  removeMapping(key: string, mapping: Mapping): void;
  setFilterSetting(key: string, name: string, value: number): void;
  setGroupMember(groupKey: string, memberKey: string, isMember: boolean): void;
  renameModule(address: number, name: string): boolean;
  renameModulePin(address: number, pin: PinRef, name: string): boolean;
  setModuleSetting(address: number, name: string, value: number): void;
  select(nodeId: string | null): void;

  discardChanges(): Promise<void>;
  applyChanges(): Promise<void>;

  exportBackup(): string;
  importBackup(text: string): Promise<void>;

  detectModules(): Promise<void>;
  forgetModule(address: number): Promise<void>;
  learnIrCode(address: number, number?: number): Promise<void>;
  cancelLearning(): void;
  renameIrCode(number: number, name: string): Promise<void>;
  forgetIrCode(number: number): Promise<void>;
  forgetEverything(): Promise<void>;
  factoryReset(): Promise<void>;

  unlock(): Promise<void>;
  changePassword(): Promise<void>;
  updateFirmware(file: File): Promise<void>;

  /** Takes the shape of the canvas, its width divided by its height */
  tidyUp(aspect?: number): void;
  toast(kind: Toast['kind'], message: string): void;
  dismissToast(id: number): void;
  ask(request: Omit<ConfirmRequest, 'resolve'>): Promise<boolean>;
  askPassword(request: Omit<PasswordRequest, 'resolve'>): Promise<string | null>;
  setDevicePanelOpen(open: boolean): void;
  setLabelsOpen(open: boolean): void;
  setLabelsAllCaps(allCaps: boolean): void;
  setTheme(theme: Theme): void;
}

export type Store = State & Actions;

const messageOf = (error: unknown): string => (error instanceof Error ? error.message : String(error));

const isUnauthorized = (error: unknown): boolean => error instanceof DeviceError && error.status === 401;

const RESTART_GRACE_MS = 3_000;
const RESTART_POLL_INTERVAL_MS = 2_000;
export const RESTART_TIMEOUT_MS = 120_000;

const LEARN_POLL_INTERVAL_MS = 1_000;
export const LEARN_TIMEOUT_MS = 30_000;

const delay = (ms: number) => new Promise<void>((resolve) => setTimeout(resolve, ms));

async function waitForRestart(device: DeviceClient): Promise<DeviceInfo | null> {
  const deadline = Date.now() + RESTART_TIMEOUT_MS;
  await delay(RESTART_GRACE_MS);
  while (Date.now() < deadline) {
    try {
      return await device.getInfo();
    } catch {
      await delay(RESTART_POLL_INTERVAL_MS);
    }
  }
  return null;
}

export function changeKey(change: Change): string {
  switch (change.kind) {
    case 'module': return `module:${change.address}`;
    case 'remove': return `remove:${change.original.id}`;
    default: return change.filter.key;
  }
}

function buildNodes(previous: AppNode[], modules: ModuleInfo[], draft: DraftFilter[], filterTypes: FilterTypeDef[], saved: Record<string, XY>): AppNode[] {
  const byId = new Map(previous.map((node) => [node.id, node]));
  let layout: Record<string, XY> | null = null;
  const fallback = (id: string): XY => (layout ??= autoLayout(modules, draft, filterTypes))[id] ?? { x: 0, y: 0 };

  const moduleNodes: AppNode[] = modules.map((module) => {
    const id = moduleNodeId(module.address);
    const existing = byId.get(id);
    return {
      ...existing,
      id,
      type: 'module',
      position: existing?.position ?? saved[moduleLayoutKey(module.address)] ?? fallback(id),
      data: { address: module.address },
      deletable: false,
    } as ModuleNode;
  });

  const filterNodes: AppNode[] = draft.map((filter) => {
    const id = filterNodeId(filter.key);
    const existing = byId.get(id);
    return {
      ...existing,
      id,
      type: 'filter',
      position: existing?.position ?? (filter.deviceId !== undefined ? saved[filterLayoutKey(filter.deviceId)] : undefined) ?? fallback(id),
      data: { key: filter.key },
      deletable: true,
    } as FilterNode;
  });

  return [...moduleNodes, ...filterNodes];
}

/** Relinks filters that were created but whose response got lost */
function reconcile(draft: DraftFilter[], device: FilterConfig[]): DraftFilter[] {
  const linked = new Set(draft.map((f) => f.deviceId).filter((id): id is string => id !== undefined));
  return draft.map((filter) => {
    if (filter.deviceId !== undefined && device.some((d) => d.id === filter.deviceId)) return filter;
    const created = device.find((d) => !linked.has(d.id) && d.name === filter.name && d.type === filter.type);
    if (created) {
      linked.add(created.id);
      return { ...filter, deviceId: created.id };
    }
    return filter.deviceId !== undefined ? { ...filter, deviceId: undefined } : filter;
  });
}

let toastId = 0;

export const useStore = create<Store>()((set, get) => {
  const client = () => new DeviceClient(get().host, get().password);
  const initialHost = (typeof window !== 'undefined' && new URLSearchParams(window.location.search).get('host')) || loadSetting('host', '192.168.1.199');

  const currentLayout = (): Record<string, XY> => {
    const { nodes, draft } = get();
    const layout: Record<string, XY> = {};
    for (const node of nodes) {
      const ref = parseNodeId(node.id);
      if (ref?.kind === 'module') layout[moduleLayoutKey(ref.address)] = node.position;
      if (ref?.kind === 'filter') {
        const filter = draft.find((f) => f.key === ref.key);
        if (filter?.deviceId) layout[filterLayoutKey(filter.deviceId)] = node.position;
      }
    }
    return layout;
  };

  const persistLayout = () => saveLayout(get().host, currentLayout());

  const setDraft = (changed: DraftFilter[]) => {
    const { nodes, modules, filterTypes, host } = get();
    const draft = pruneMembers(changed, filterTypes);
    set({ draft, nodes: buildNodes(nodes, modules, draft, filterTypes, loadLayout(host)) });
  };

  const operate = async (label: string, operation: () => Promise<string | void>, options: { keepDraft?: boolean } = {}) => {
    if (get().busy) return;
    set({ busy: label });
    try {
      const message = await operation();
      if (message) get().toast('success', message);
    } catch (error) {
      get().toast('error', messageOf(error));
    } finally {
      set({ busy: null });
    }
    await get().load(options);
  };

  const countChanges = (): number => {
    const { deviceFilters, draft, modules, names, moduleSettings } = get();
    return computeChanges(deviceFilters, draft).length + computeModuleChanges(modules, names, moduleSettings).length;
  };

  const confirmDiscard = async (): Promise<boolean> => {
    if (countChanges() === 0) return true;
    return get().ask({
      title: 'Discard unapplied changes?',
      body: 'This reloads the configuration from the controller, which drops the changes you have not applied yet.',
      confirmLabel: 'Discard and continue',
      danger: true,
    });
  };

  return {
    host: initialHost,
    password: loadPassword(initialHost),
    connection: 'idle',
    online: null,
    filterTypes: [],
    modules: [],
    deviceFilters: [],
    draft: [],
    names: {},
    moduleSettings: {},
    nodes: [],
    selectedEdgeIds: [],
    busy: null,
    learning: null,
    applyErrors: {},
    toasts: [],
    confirmRequest: null,
    passwordRequest: null,
    devicePanelOpen: false,
    labelsOpen: false,
    labelsAllCaps: loadSetting('labelsAllCaps', 'true') === 'true',
    theme: loadSetting('theme', 'system') as Theme,

    setHost(host) {
      const trimmed = host.trim();
      if (!trimmed || trimmed === get().host) return;
      saveSetting('host', trimmed);
      set({ host: trimmed, password: loadPassword(trimmed), nodes: [], draft: [], names: {}, moduleSettings: {}, modules: [], deviceFilters: [], info: undefined, online: null, applyErrors: {}, learning: null });
      void get().load();
    },

    async load({ keepDraft = false } = {}) {
      const device = client();
      set({ connection: 'loading', loadError: undefined });

      try {
        const filterTypes = await device.getKnownFilters();
        const modules = await device.getModules();
        const deviceFilters = withCurrentSettings(await device.getFilters(), filterTypes);
        if (device.host !== get().host) return; // Switched devices meanwhile

        const draft = keepDraft ? withCurrentSettings(reconcile(get().draft, deviceFilters), filterTypes) : draftFromDevice(deviceFilters);
        set({
          connection: 'ready',
          online: true,
          filterTypes,
          modules,
          deviceFilters,
          draft,
          names: keepDraft ? pruneNames(get().names, modules) : {},
          moduleSettings: keepDraft ? pruneModuleSettings(get().moduleSettings, modules) : {},
          nodes: buildNodes(keepDraft ? get().nodes : [], modules, draft, filterTypes, loadLayout(device.host)),
          applyErrors: keepDraft ? get().applyErrors : {},
        });
      } catch (error) {
        if (device.host !== get().host) return;
        if (isUnauthorized(error)) {
          set({ connection: 'locked', online: true, loadError: messageOf(error) });
          void get().unlock();
        } else {
          set({ connection: 'error', online: false, loadError: messageOf(error) });
        }
      }

      void get().refreshInfo();
    },

    async refreshInfo() {
      const device = client();
      try {
        const info = await device.getInfo();
        if (device.host === get().host) set({ info, infoAt: Date.now(), online: true });
      } catch {
        if (device.host === get().host) set({ online: false });
      }
    },

    onNodesChange(changes) {
      const removed = changes
        .getByType('remove')
        .map((change) => parseNodeId(change.id))
        .filter((ref) => ref?.kind === 'filter') as Array<{ kind: 'filter'; key: string }>;

      const dragEnded = changes.getByType('position').some((change) => change.dragging === false);
      set({ nodes: changes.applyTo(get().nodes) });

      if (removed.length > 0) {
        const keys = new Set(removed.map((ref) => ref.key));
        setDraft(get().draft.filter((f) => !keys.has(f.key)));
      }
      if (dragEnded) persistLayout();
    },

    onEdgesChange(changes) {
      let { draft, selectedEdgeIds } = get();

      for (const change of changes) {
        if (change.type === 'select') {
          selectedEdgeIds = change.selected
            ? [...new Set([...selectedEdgeIds, change.id])]
            : selectedEdgeIds.filter((id) => id !== change.id);
        } else if (change.type === 'remove') {
          const parsed = parseEdgeId(change.id);
          if (parsed) draft = disconnect(draft, parsed.filterKey, parsed.mapping);
          selectedEdgeIds = selectedEdgeIds.filter((id) => id !== change.id);
        }
      }

      set({ selectedEdgeIds });
      if (draft !== get().draft) setDraft(draft);
    },

    connect(connection) {
      const { draft, modules, filterTypes } = get();
      const resolved = resolveConnection(connection, { draft, modules, filterTypes });
      if (!resolved.ok) {
        get().toast('error', resolved.reason);
        return;
      }

      const result = connect(draft, resolved.filterKey, resolved.mapping);
      if (!result.ok) {
        get().toast('error', result.reason);
        return;
      }

      setDraft(result.draft);
    },

    explainRejectedConnection(connection) {
      const { draft, modules, filterTypes } = get();
      const resolved = resolveConnection(connection, { draft, modules, filterTypes });
      if (!resolved.ok) get().toast('error', resolved.reason);
    },

    addFilter(type, position) {
      const { draft, nodes, filterTypes } = get();
      const settings = defaultSettings(filterTypes.find((t) => t.type === type));
      const filter: DraftFilter = { key: newKey(), name: suggestName(type, draft), type, connections: [], settings };
      const node: FilterNode = { id: filterNodeId(filter.key), type: 'filter', position, data: { key: filter.key }, deletable: true, selected: true };
      set({
        draft: [...draft, filter],
        nodes: [...nodes.map((n) => (n.selected ? { ...n, selected: false } : n)), node],
      });
    },

    setGroupMember(groupKey, memberKey, isMember) {
      setDraft(setMember(get().draft, groupKey, memberKey, isMember));
    },

    renameFilter(key, name) {
      setDraft(get().draft.map((f) => (f.key === key ? { ...f, name } : f)));
    },

    changeFilterType(key, type) {
      const { draft, filterTypes } = get();
      const filter = draft.find((f) => f.key === key);
      const newType = filterTypes.find((t) => t.type === type);
      if (!filter || !newType || filter.type === type) return;

      const result = changeType(filter, newType, filterTypes.find((t) => t.type === filter.type));
      if (result.dropped > 0) {
        get().toast('info', `${result.dropped} wire${result.dropped === 1 ? '' : 's'} did not fit the ${type} filter and ${result.dropped === 1 ? 'was' : 'were'} removed`);
      }
      setDraft(draft.map((f) => (f.key === key ? result.filter : f)));
    },

    removeFilter(key) {
      setDraft(get().draft.filter((f) => f.key !== key));
    },

    setFilterSetting(key, name, value) {
      setDraft(get().draft.map((f) => (f.key === key ? { ...f, settings: { ...f.settings, [name]: value } } : f)));
    },

    removeMapping(key, mapping) {
      setDraft(disconnect(get().draft, key, mapping));
    },

    renameModule(address, name) {
      const problem = validatePinName(name);
      if (problem) {
        get().toast('error', `Module name: ${problem}`);
        return false;
      }
      set({ names: setModuleName(get().names, get().modules, address, name) });
      return true;
    },

    renameModulePin(address, pin, name) {
      const problem = validatePinName(name);
      if (problem) {
        get().toast('error', `Pin name: ${problem}`);
        return false;
      }
      set({ names: setPinName(get().names, get().modules, address, pin, name) });
      return true;
    },

    setModuleSetting(address, name, value) {
      set({ moduleSettings: setModuleSetting(get().moduleSettings, get().modules, address, name, value) });
    },

    select(nodeId) {
      set({ nodes: get().nodes.map((n) => ((n.id === nodeId) === !!n.selected ? n : { ...n, selected: n.id === nodeId })) });
    },

    async discardChanges() {
      const { deviceFilters, nodes, modules, filterTypes, host } = get();
      const draft = draftFromDevice(deviceFilters);
      set({ draft, names: {}, moduleSettings: {}, applyErrors: {}, nodes: buildNodes(nodes.filter((n) => n.type === 'module'), modules, draft, filterTypes, loadLayout(host)) });
    },

    async applyChanges() {
      const { deviceFilters, draft, modules, filterTypes, names, moduleSettings } = get();
      if (get().busy) return;

      const problems = validateDraft({ draft, modules, filterTypes });
      if (problems.size > 0) {
        get().toast('error', 'Fix the highlighted filters first');
        return;
      }

      // Removals go first, so a filter that gets another type never runs next to its replacement. Groups go last, as they need the ids of the filters in them
      const order: Record<Change['kind'], number> = { module: 0, remove: 1, update: 2, create: 3 };
      const rank = (change: Change) => ((change.kind === 'update' || change.kind === 'create') && change.filter.members?.length ? 4 : order[change.kind]);
      const pending: Change[] = [...computeModuleChanges(modules, names, moduleSettings), ...computeChanges(deviceFilters, draft)].sort((a, b) => rank(a) - rank(b));
      if (pending.length === 0) return;

      const device = client();
      const total = pending.length;
      const errors: Record<string, string> = {};
      const markCreated = (key: string, deviceId: string) =>
        set({ draft: get().draft.map((f) => (f.key === key ? { ...f, deviceId } : f)) });

      const notCreated = new Set(pending.flatMap((change) => (change.kind === 'create' ? [change.filter.key] : [])));
      const idOfMember = (key: string): string => {
        const member = get().draft.find((f) => f.key === key);
        if (!member?.deviceId || notCreated.has(key)) throw new Error(`${member?.name ?? 'A member'} is not on the controller yet`);
        return member.deviceId;
      };
      const definitionOf = (filter: DraftFilter) => toFilterDefinition(filter, filterTypes.find((t) => t.type === filter.type), idOfMember);

      const describe = (change: Change): string => {
        switch (change.kind) {
          case 'module': return change.settings ? `Updating A${change.address}` : `Naming ${change.rename ? '' : 'pins of '}A${change.address}`;
          case 'remove': return `Removing ${change.original.name}`;
          case 'create': return `Creating ${change.filter.name}`;
          case 'update': return `Updating ${change.filter.name}`;
        }
      };

      const run = async (change: Change): Promise<void> => {
        switch (change.kind) {
          case 'module':
            await device.updateModule(change.address, {
              name: change.rename?.to,
              pins: change.renames.map((r) => ({ pin: r.pin, name: r.to })),
              settings: change.settings && Object.fromEntries(change.settings.map((s) => [s.name, s.to])),
            });
            break;
          case 'remove':
            await device.removeFilter(change.original.id);
            break;
          case 'update':
            await device.updateFilter(change.original.id, definitionOf(change.filter));
            break;
          case 'create':
            markCreated(change.filter.key, await device.createFilter(definitionOf(change.filter)));
            notCreated.delete(change.filter.key);
            break;
        }
      };

      set({ busy: 'Applying changes', applyProgress: { done: 0, total }, applyErrors: {} });

      let done = 0;
      for (const change of pending) {
        set({ applyProgress: { done, total, current: describe(change) } });
        try {
          await run(change);
          done++;
        } catch (error) {
          errors[changeKey(change)] = messageOf(error);
        }
      }

      set({ busy: null, applyProgress: undefined });
      await get().load({ keepDraft: true });
      set({ applyErrors: errors });
      persistLayout();

      if (done === total) get().toast('success', `Applied ${total} change${total === 1 ? '' : 's'}`);
      else get().toast('error', `${total - done} of ${total} change${total === 1 ? '' : 's'} failed; see the changes list`);
    },

    exportBackup() {
      const { modules, deviceFilters, host } = get();
      return serializeBackup(createBackup(modules, deviceFilters, { ...loadLayout(host), ...currentLayout() }, new Date()));
    },

    async importBackup(text) {
      if (get().busy) return;

      const parsed = parseBackup(text);
      if (!parsed.ok) {
        get().toast('error', parsed.reason);
        return;
      }

      const { modules, deviceFilters, filterTypes, nodes, host } = get();
      const backup = { ...parsed.backup, filters: withCurrentSettings(parsed.backup.filters, filterTypes) };
      const restored = restoreBackup(backup, modules, deviceFilters);
      const draft = pruneMembers(restored.draft, filterTypes);
      const filterCount = parsed.backup.filters.length;
      const unapplied = countChanges();
      const confirmed = await get().ask({
        title: 'Restore this backup?',
        body:
          `Its ${filterCount} filter${filterCount === 1 ? '' : 's'}, module names, pin names and module settings replace what is on the canvas, as unapplied changes: nothing reaches the controller until you Apply.` +
          (unapplied > 0 ? ` Your ${unapplied} unapplied change${unapplied === 1 ? ' is' : 's are'} dropped.` : ''),
        details: restored.warnings,
        confirmLabel: 'Restore',
      });
      if (!confirmed) return;

      const placed = buildNodes(nodes.filter((n) => n.type === 'module'), modules, draft, filterTypes, loadLayout(host))
        .map((node) => ({ ...node, position: restored.positions[node.id] ?? node.position }));
      set({ draft, names: restored.names, moduleSettings: restored.moduleSettings, nodes: placed, selectedEdgeIds: [], applyErrors: {} });

      const changes = countChanges();
      if (changes === 0) get().toast('success', 'The controller already matches the backup');
      else get().toast('info', `Restored the backup as ${changes} unapplied change${changes === 1 ? '' : 's'}; review them, then Apply`);
    },

    async detectModules() {
      if (!(await confirmDiscard())) return;
      await operate('Scanning the bus', async () => {
        const found = await client().detectModules();
        return found === 0 ? 'No new modules found' : `Found ${found} new module${found === 1 ? '' : 's'}`;
      });
    },

    async forgetModule(address) {
      const connected = get().deviceFilters.filter((f) => f.connections.some((m) => m.address === address));
      const confirmed = await get().ask({
        title: `Forget module A${address}?`,
        body:
          connected.length > 0
            ? `The controller also removes the ${connected.length} filter${connected.length === 1 ? '' : 's'} wired to it: ${connected.map((f) => f.name).join(', ')}. Unapplied changes are discarded.`
            : 'The module disappears from the configuration until it is detected again. Unapplied changes are discarded.',
        confirmLabel: 'Forget module',
        danger: true,
      });
      if (!confirmed) return;

      await operate('Forgetting module', async () => {
        await client().forgetModule(address);
        return `Forgot module A${address}`;
      });
    },

    async learnIrCode(address, number) {
      if (get().busy || get().learning) return;

      const device = client();
      const learning: IrCodeLearning = { address, number };
      const deadline = Date.now() + LEARN_TIMEOUT_MS;
      set({ learning });
      try {
        while (get().learning === learning) {
          const learned = await device.learnIrCode(address, number);
          if (learned !== null) {
            if (device.host !== get().host) return;
            await get().load({ keepDraft: true });
            get().toast('success', `Learned IR code ${learned}: wire it like a button, on any module with an IR receiver`);
            break;
          }

          if (Date.now() >= deadline) {
            get().toast('error', 'The module did not receive an IR code');
            break;
          }
          await delay(LEARN_POLL_INTERVAL_MS);
        }
      } catch (error) {
        get().toast('error', messageOf(error));
      } finally {
        if (get().learning === learning) set({ learning: null });
      }
    },

    cancelLearning() {
      set({ learning: null });
    },

    async renameIrCode(number, name) {
      await operate('Renaming the IR code', async () => {
        await client().renameIrCode(number, name);
      }, { keepDraft: true });
    },

    async forgetIrCode(number) {
      await operate('Forgetting the IR code', async () => {
        await client().forgetIrCode(number);
        return `Forgot IR code ${number}`;
      }, { keepDraft: true });
    },

    async forgetEverything() {
      const confirmed = await get().ask({
        title: 'Forget all modules and filters?',
        body: 'This wipes the whole configuration on the controller. Wi-Fi and MQTT settings are kept.',
        confirmLabel: 'Forget everything',
        danger: true,
        typeToConfirm: 'forget everything',
      });
      if (!confirmed) return;

      await operate('Forgetting everything', async () => {
        await client().forgetEverything();
        return 'Forgot all modules and filters';
      });
    },

    async factoryReset() {
      const confirmed = await get().ask({
        title: 'Factory reset?',
        body: 'This clears the Wi-Fi and MQTT credentials and the password. After a reboot the controller starts its setup access point and is no longer reachable here.',
        confirmLabel: 'Reset credentials',
        danger: true,
        typeToConfirm: get().host,
      });
      if (!confirmed) return;

      const { host } = get();
      set({ busy: 'Resetting' });
      try {
        get().toast('success', (await client().factoryReset()).trim());
        savePassword(host, '');
        set({ password: '' });
      } catch (error) {
        get().toast('error', messageOf(error));
      } finally {
        set({ busy: null });
      }
      await get().refreshInfo();
    },

    async unlock() {
      if (get().passwordRequest) return;

      const { host, password: refused } = get();
      const password = await get().askPassword({
        title: 'Password required',
        body: refused
          ? `The controller at ${host} refused the stored password. Enter its current password.`
          : `The controller at ${host} is protected by a password.`,
        confirmLabel: 'Unlock',
      });
      if (password === null || host !== get().host) return;

      savePassword(host, password);
      set({ password });
      await get().load({ keepDraft: get().draft.length > 0 });
    },

    async changePassword() {
      if (get().busy) return;

      const { host, info } = get();
      const password = await get().askPassword({
        title: info?.passwordSet ? 'Change the password' : 'Set a password',
        body: `Every request to ${host} then needs it, except for its status. The configurator remembers it for this controller. A forgotten password can only be cleared by erasing the controller's NVS over USB.`,
        confirmLabel: 'Set password',
        isNewPassword: true,
      });
      if (password === null || host !== get().host) return;

      set({ busy: 'Setting the password' });
      try {
        await client().setPassword(password);
        savePassword(host, password);
        set({ password });
        get().toast('success', 'Password set');
      } catch (error) {
        get().toast('error', messageOf(error));
        if (isUnauthorized(error)) void get().unlock();
      } finally {
        set({ busy: null });
      }
      await get().refreshInfo();
    },

    async updateFirmware(file) {
      if (get().busy) return;

      const { host, info: before } = get();
      const confirmed = await get().ask({
        title: 'Update the firmware?',
        body: `This uploads ${file.name} (${Math.round(file.size / 1024)} KB) to ${host}, which then restarts with it and is offline for a moment. If the new firmware does not start properly, the controller goes back to the current one.`,
        confirmLabel: 'Update and restart',
      });
      if (!confirmed || host !== get().host) return;

      const device = client();
      set({ busy: 'Updating the firmware', firmwareUpdate: 'uploading' });
      try {
        await device.updateFirmware(new Uint8Array(await file.arrayBuffer()));
        set({ firmwareUpdate: 'restarting' });
        get().toast('info', 'Firmware uploaded, waiting for the controller to restart');

        const after = await waitForRestart(device);
        if (!after) {
          get().toast('error', `The controller at ${host} did not come back within ${RESTART_TIMEOUT_MS / 60_000} minutes`);
        } else {
          if (device.host === get().host) set({ info: after, infoAt: Date.now(), online: true });
          if (before?.partition !== undefined && after.partition === before.partition) {
            get().toast('error', `The new firmware did not start properly: the controller went back to version ${after.version ?? '?'}`);
          } else {
            get().toast('success', `Firmware updated to version ${after.version ?? '?'}`);
          }
        }
      } catch (error) {
        get().toast('error', messageOf(error));
        if (isUnauthorized(error)) void get().unlock();
      } finally {
        set({ busy: null, firmwareUpdate: undefined });
      }
      await get().load({ keepDraft: true });
    },

    tidyUp(aspect) {
      const { modules, draft, filterTypes, nodes } = get();
      const layout = autoLayout(modules, draft, filterTypes, aspect);
      set({ nodes: nodes.map((n) => ({ ...n, position: layout[n.id] ?? n.position })) });
      persistLayout();
    },

    toast(kind, message) {
      const id = ++toastId;
      set({ toasts: [...get().toasts.slice(-3), { id, kind, message }] });
      setTimeout(() => get().dismissToast(id), kind === 'error' ? 8000 : 4500);
    },

    dismissToast(id) {
      set({ toasts: get().toasts.filter((t) => t.id !== id) });
    },

    ask(request) {
      return new Promise<boolean>((resolve) => {
        set({
          confirmRequest: {
            ...request,
            resolve: (confirmed) => {
              set({ confirmRequest: null });
              resolve(confirmed);
            },
          },
        });
      });
    },

    askPassword(request) {
      return new Promise<string | null>((resolve) => {
        set({
          passwordRequest: {
            ...request,
            resolve: (password) => {
              set({ passwordRequest: null });
              resolve(password);
            },
          },
        });
      });
    },

    setDevicePanelOpen(open) {
      set({ devicePanelOpen: open });
    },

    setLabelsOpen(open) {
      set({ labelsOpen: open });
    },

    setLabelsAllCaps(allCaps) {
      saveSetting('labelsAllCaps', String(allCaps));
      set({ labelsAllCaps: allCaps });
    },

    setTheme(theme) {
      saveSetting('theme', theme);
      set({ theme });
    },
  };
});
