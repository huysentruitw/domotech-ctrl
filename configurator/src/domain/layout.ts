import type { FilterTypeDef, ModuleInfo, PinDef } from '../api/model';
import { filterNodeId, moduleNodeId, type DraftFilter } from './draft';

export interface XY {
  x: number;
  y: number;
}

export const NODE_WIDTH = 232;
export const HEADER_HEIGHT = 46;
export const ROW_HEIGHT = 26;
const NODE_PADDING = 10;
const GAP = 28;
const COLUMN_X = { sources: 0, filters: 420, sinks: 840 } as const;

export const moduleLayoutKey = (address: number): string => `module:${address}`;
export const filterLayoutKey = (deviceId: string): string => `filter:${deviceId}`;

/** Channel by channel, input first */
export function orderModulePins(module: Pick<ModuleInfo, 'inputs' | 'outputs'>): PinDef[] {
  const pins = [...module.inputs, ...module.outputs];
  return pins.sort((a, b) => a.index - b.index || (a.direction === 'I' ? -1 : 1));
}

export function isSourceModule(module: ModuleInfo): boolean {
  return module.type.startsWith('PushButton') || module.inputs.length === 0;
}

export function moduleHeight(module: ModuleInfo): number {
  return HEADER_HEIGHT + Math.max(1, module.inputs.length + module.outputs.length) * ROW_HEIGHT + NODE_PADDING;
}

/** Feedback pins carry the state back from the side they control */
export const isFeedbackPin = (pin: PinDef): boolean => /feedback$/i.test(pin.name);

/**
 * Inputs on the left and outputs on the right, except feedback pins, which go on the opposite side:
 * a feedback input faces the module it controls, a feedback output faces the module that drives it.
 */
export function filterPinColumns(type: Pick<FilterTypeDef, 'inputs' | 'outputs'> | undefined): { left: PinDef[]; right: PinDef[] } {
  const inputs = type?.inputs ?? [];
  const outputs = type?.outputs ?? [];
  return {
    left: [...inputs.filter((p) => !isFeedbackPin(p)), ...outputs.filter(isFeedbackPin)],
    right: [...outputs.filter((p) => !isFeedbackPin(p)), ...inputs.filter(isFeedbackPin)],
  };
}

export function filterHeight(type: FilterTypeDef | undefined): number {
  const { left, right } = filterPinColumns(type);
  const rows = Math.max(1, left.length, right.length);
  return HEADER_HEIGHT + rows * ROW_HEIGHT + NODE_PADDING;
}

function stack(ids: string[], heights: Map<string, number>, x: number, positions: Record<string, XY>, preferredY?: Map<string, number>) {
  let y = 0;
  for (const id of ids) {
    const height = heights.get(id) ?? 80;
    const wanted = preferredY?.get(id);
    if (wanted !== undefined) y = Math.max(y, wanted - height / 2);
    positions[id] = { x, y };
    y += height + GAP;
  }
}

/** Source modules | filters | driven modules; filters sit near the modules they connect to */
export function autoLayout(modules: ModuleInfo[], draft: DraftFilter[], filterTypes: FilterTypeDef[]): Record<string, XY> {
  const positions: Record<string, XY> = {};
  const heights = new Map<string, number>();

  for (const module of modules) heights.set(moduleNodeId(module.address), moduleHeight(module));
  for (const filter of draft) heights.set(filterNodeId(filter.key), filterHeight(filterTypes.find((t) => t.type === filter.type)));

  const sorted = [...modules].sort((a, b) => a.address - b.address);
  stack(sorted.filter(isSourceModule).map((m) => moduleNodeId(m.address)), heights, COLUMN_X.sources, positions);
  stack(sorted.filter((m) => !isSourceModule(m)).map((m) => moduleNodeId(m.address)), heights, COLUMN_X.sinks, positions);

  const pinY = (address: number, pin: { direction: string; index: number }): number | undefined => {
    const module = modules.find((m) => m.address === address);
    const position = positions[moduleNodeId(address)];
    if (!module || !position) return undefined;
    const row = orderModulePins(module).findIndex((p) => p.direction === pin.direction && p.index === pin.index);
    return position.y + HEADER_HEIGHT + Math.max(0, row) * ROW_HEIGHT + ROW_HEIGHT / 2;
  };

  const preferredY = new Map<string, number>();
  for (const filter of draft) {
    const ys = filter.connections.map((m) => pinY(m.address, m.remote)).filter((y): y is number => y !== undefined);
    if (ys.length > 0) preferredY.set(filterNodeId(filter.key), ys.reduce((a, b) => a + b, 0) / ys.length);
  }

  const filterIds = draft
    .map((f) => filterNodeId(f.key))
    .sort((a, b) => (preferredY.get(a) ?? Number.MAX_SAFE_INTEGER) - (preferredY.get(b) ?? Number.MAX_SAFE_INTEGER));
  stack(filterIds, heights, COLUMN_X.filters, positions, preferredY);

  return positions;
}
