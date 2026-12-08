import { useMemo } from 'react';

import type { ModuleInfo } from '../api/model';
import { applyPinNames, computeChanges, computeModuleChanges, describeUpdate, validateDraft, type Change } from '../domain/draft';
import { useStore } from '../state/store';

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
  const pinNames = useStore((s) => s.pinNames);
  return useMemo(
    () => [...computeModuleChanges(modules, pinNames), ...computeChanges(deviceFilters, draft)],
    [draft, deviceFilters, modules, pinNames],
  );
}

export function useModules(): ModuleInfo[] {
  const modules = useStore((s) => s.modules);
  const pinNames = useStore((s) => s.pinNames);
  return useMemo(() => applyPinNames(modules, pinNames), [modules, pinNames]);
}

export function useModule(address: number): ModuleInfo | undefined {
  const modules = useModules();
  return useMemo(() => modules.find((m) => m.address === address), [modules, address]);
}

export function usePinNameEdited(address: number, pinKey: string): boolean {
  return useStore((s) => s.pinNames[`${address}:${pinKey}`] !== undefined);
}

export type FilterStatus = 'new' | 'edited' | 'applied';

export function useFilterStatus(key: string): FilterStatus {
  return useStore((s) => {
    const filter = s.draft.find((f) => f.key === key);
    const original = filter?.originalId !== undefined ? s.deviceFilters.find((f) => f.id === filter.originalId) : undefined;
    if (!filter || !original) return 'new';
    return describeUpdate(original, filter).length > 0 ? 'edited' : 'applied';
  });
}
