import { useMemo } from 'react';

import type { ModuleInfo } from '../api/model';
import { applyModuleSettings, applyNames, computeChanges, computeModuleChanges, describeUpdate, validateDraft, type Change } from '../domain/draft';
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
  const names = useStore((s) => s.names);
  const moduleSettings = useStore((s) => s.moduleSettings);
  return useMemo(
    () => [...computeModuleChanges(modules, names, moduleSettings), ...computeChanges(deviceFilters, draft)],
    [draft, deviceFilters, modules, names, moduleSettings],
  );
}

export function useModules(): ModuleInfo[] {
  const modules = useStore((s) => s.modules);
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

export type FilterStatus = 'new' | 'edited' | 'applied';

export function useFilterStatus(key: string): FilterStatus {
  return useStore((s) => {
    const filter = s.draft.find((f) => f.key === key);
    const original = filter?.deviceId !== undefined ? s.deviceFilters.find((f) => f.id === filter.deviceId) : undefined;
    if (!filter || !original) return 'new';
    return describeUpdate(original, filter, s.draft, s.deviceFilters).length > 0 ? 'edited' : 'applied';
  });
}
