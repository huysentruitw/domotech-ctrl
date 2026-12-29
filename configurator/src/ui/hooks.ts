import { useReactFlow } from '@xyflow/react';
import { createContext, useCallback, useContext, useEffect, useMemo, useState } from 'react';
import { useShallow } from 'zustand/react/shallow';

import { DeviceClient } from '../api/device';
import type { ModuleInfo } from '../api/model';
import { applyIrCodes, applyModuleSettings, applyNames, computeChanges, computeModuleChanges, describeUpdate, validateDraft, type Change } from '../domain/draft';
import type { Highlight } from '../domain/overview';
import { useStore } from '../state/store';

/** Null when nothing fades */
export const HighlightContext = createContext<Highlight | null>(null);

export function useFaded(nodeId: string): boolean {
  const highlight = useContext(HighlightContext);
  return highlight !== null && !highlight.nodeIds.has(nodeId);
}

export function useSelectedNodeIds(): string[] {
  return useStore(useShallow((s) => s.nodes.filter((n) => n.selected).map((n) => n.id)));
}

/** Selects a filter or module and brings it into view */
export function useJumpTo(): (nodeId: string) => void {
  const select = useStore((s) => s.select);
  const { fitView } = useReactFlow();
  return useCallback(
    (nodeId) => {
      select(nodeId);
      void fitView({ nodes: [{ id: nodeId }], maxZoom: 1, padding: '10%', duration: 300 });
    },
    [select, fitView],
  );
}

export function useProblems(): Map<string, string[]> {
  const draft = useStore((s) => s.draft);
  const modules = useStore((s) => s.modules);
  const filterTypes = useStore((s) => s.filterTypes);
  return useMemo(() => validateDraft({ draft, modules, filterTypes }), [draft, modules, filterTypes]);
}

export function useChanges(): Change[] {
  const draft = useStore((s) => s.draft);
  const deviceFilters = useStore((s) => s.deviceFilters);
  const modules = useStore((s) => s.modules);
  const names = useStore((s) => s.names);
  const moduleSettings = useStore((s) => s.moduleSettings);
  const irCodes = useStore((s) => s.irCodes);
  return useMemo(
    () => [...computeModuleChanges(modules, names, moduleSettings, irCodes), ...computeChanges(deviceFilters, draft)],
    [draft, deviceFilters, modules, names, moduleSettings, irCodes],
  );
}

/** With the pins of the IR codes that are not on the controller yet */
export function useModulesWithIrCodes(): ModuleInfo[] {
  const modules = useStore((s) => s.modules);
  const irCodes = useStore((s) => s.irCodes);
  return useMemo(() => applyIrCodes(modules, irCodes), [modules, irCodes]);
}

export function useModules(): ModuleInfo[] {
  const modules = useModulesWithIrCodes();
  const names = useStore((s) => s.names);
  const moduleSettings = useStore((s) => s.moduleSettings);
  return useMemo(() => applyModuleSettings(applyNames(modules, names), moduleSettings), [modules, names, moduleSettings]);
}

export function useModule(address: number): ModuleInfo | undefined {
  const modules = useModules();
  return useMemo(() => modules.find((m) => m.address === address), [modules, address]);
}

/** The key of a module or pin, see NameDraft */
export function useNameEdited(key: string): boolean {
  return useStore((s) => s.names[key] !== undefined);
}

/** Loads something from the controller that is not part of the store. Pass a `load` that stays the same function */
export function useDeviceData<T>(load: (client: DeviceClient) => Promise<T>, autoRefreshMs?: number) {
  const host = useStore((s) => s.host);
  const password = useStore((s) => s.password);
  const [data, setData] = useState<T | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [loading, setLoading] = useState(false);

  const refresh = useCallback(async () => {
    setLoading(true);
    try {
      setData(await load(new DeviceClient(host, password)));
      setError(null);
    } catch (e) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setLoading(false);
    }
  }, [host, password, load]);

  useEffect(() => {
    void refresh();
    if (!autoRefreshMs) return;
    const timer = setInterval(() => void refresh(), autoRefreshMs);
    return () => clearInterval(timer);
  }, [refresh, autoRefreshMs]);

  return { data, error, loading, refresh };
}

export type FilterStatus = 'new' | 'edited' | 'applied';

export function useFilterStatus(key: string): FilterStatus {
  return useStore((s) => {
    const filter = s.draft.find((f) => f.key === key);
    const original = filter?.deviceId !== undefined ? s.deviceFilters.find((f) => f.id === filter.deviceId) : undefined;
    if (!filter || !original) return 'new';
    return describeUpdate(original, filter, s.draft, s.deviceFilters).length > 0 ? 'edited' : 'applied';
  });
}
