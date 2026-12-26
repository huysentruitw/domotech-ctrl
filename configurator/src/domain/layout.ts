import { samePin, type FilterTypeDef, type Mapping, type ModuleInfo, type PinDef, type PinRef } from '../api/model';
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
const COLUMN_X = { sources: 0, filters: 420, drivers: 840 } as const;
const BLOCK_GAP_X = 200;
const BLOCK_GAP_Y = 110;
/** Width to height, for when the real shape of the canvas is not known */
const DEFAULT_ASPECT = 1.5;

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

/**
 * The side of a module its pins go on: the one most of its wires run to. Undefined when nothing pulls it either way.
 */
export function moduleSide(address: number, draft: DraftFilter[], xOf: (nodeId: string) => number | undefined): 'left' | 'right' | undefined {
  const moduleX = xOf(moduleNodeId(address));
  if (moduleX === undefined) return undefined;

  let pull = 0;
  for (const filter of draft) {
    const filterX = xOf(filterNodeId(filter.key));
    if (filterX !== undefined) pull += Math.sign(filterX - moduleX) * wiresTo(filter, address).length;
  }
  return pull === 0 ? undefined : pull > 0 ? 'right' : 'left';
}

/** Driven modules, usually one, with the filters that control them and the modules that feed those filters */
interface Block {
  drivers: ModuleInfo[];
  filters: DraftFilter[];
  sources: ModuleInfo[];
}

interface Placed {
  positions: Record<string, XY>;
  width: number;
  height: number;
}

const wiresTo = (filter: DraftFilter, address: number): Mapping[] => filter.connections.filter((m) => m.address === address);

const average = (values: number[]): number | undefined => (values.length > 0 ? values.reduce((a, b) => a + b, 0) / values.length : undefined);

/** The candidate with the highest score, the first one on a tie, or undefined when all score zero */
function best<T>(candidates: T[], score: (candidate: T) => number): T | undefined {
  let winner: T | undefined;
  let highest = 0;
  for (const candidate of candidates) {
    const value = score(candidate);
    if (value > highest) [winner, highest] = [candidate, value];
  }
  return winner;
}

/**
 * Every filter goes with the driven module it has the most wires to, every source module with the block it feeds most.
 * A driven module whose filters all went elsewhere joins them. What is left has no wires at all.
 */
function groupIntoBlocks(modules: ModuleInfo[], draft: DraftFilter[]): { blocks: Block[]; unusedModules: ModuleInfo[]; unusedFilters: DraftFilter[] } {
  const sources = modules.filter(isSourceModule);
  const blocks: Block[] = modules.filter((m) => !isSourceModule(m)).map((driver) => ({ drivers: [driver], filters: [], sources: [] }));

  const wiresToBlock = (block: Block, address: number): number => block.filters.reduce((sum, f) => sum + wiresTo(f, address).length, 0);

  const undriven: DraftFilter[] = [];
  for (const filter of draft) {
    const block = best(blocks, (b) => wiresTo(filter, b.drivers[0].address).length);
    if (block) block.filters.push(filter);
    else undriven.push(filter);
  }

  for (const { drivers } of blocks.filter((b) => b.filters.length === 0)) {
    best(blocks, (b) => wiresToBlock(b, drivers[0].address))?.drivers.push(drivers[0]);
  }

  const homes = new Map<number, Block>();
  for (const source of sources) {
    const block = best(blocks, (b) => wiresToBlock(b, source.address));
    if (!block) continue;
    block.sources.push(source);
    homes.set(source.address, block);
  }

  // Filters that drive nothing, such as a temperature sensor, stay with the module they read
  const unusedFilters: DraftFilter[] = [];
  for (const filter of undriven) {
    const source = best(sources, (m) => wiresTo(filter, m.address).length);
    if (!source) {
      unusedFilters.push(filter);
      continue;
    }
    let block = homes.get(source.address);
    if (!block) {
      block = { drivers: [], filters: [], sources: [source] };
      blocks.push(block);
      homes.set(source.address, block);
    }
    block.filters.push(filter);
  }

  const used = blocks.filter((b) => b.filters.length > 0);
  const isPlaced = (m: ModuleInfo): boolean => homes.has(m.address) || used.some((b) => b.drivers.includes(m));
  return { blocks: used, unusedModules: modules.filter((m) => !isPlaced(m)), unusedFilters };
}

interface ColumnItem {
  id: string;
  height: number;
  /** Where the middle of the node wants to be */
  center?: number;
}

const columnHeight = (heights: number[]): number => heights.reduce((sum, h) => sum + h, 0) + GAP * Math.max(0, heights.length - 1);

/** Puts nodes under each other, as close to where they want to be as fits within the height; returns their tops */
function placeColumn(items: ColumnItem[], height: number): Map<string, number> {
  const sorted = [...items].sort((a, b) => (a.center ?? Number.MAX_VALUE) - (b.center ?? Number.MAX_VALUE));
  const tops: number[] = [];

  let next = 0;
  for (const item of sorted) {
    const top = item.center === undefined ? next : Math.max(next, item.center - item.height / 2);
    tops.push(top);
    next = top + item.height + GAP;
  }

  let limit = height;
  for (let i = sorted.length - 1; i >= 0; i--) {
    tops[i] = Math.min(tops[i], limit - sorted[i].height);
    limit = tops[i] - GAP;
  }

  return new Map(sorted.map((item, i) => [item.id, tops[i]]));
}

const pinOffset = (row: number): number => HEADER_HEIGHT + Math.max(0, row) * ROW_HEIGHT + ROW_HEIGHT / 2;

const modulePinOffset = (module: ModuleInfo, pin: PinRef): number => pinOffset(orderModulePins(module).findIndex((p) => samePin(p, pin)));

function filterPinOffset(type: FilterTypeDef | undefined, pin: PinRef): number {
  const { left, right } = filterPinColumns(type);
  return pinOffset(Math.max(left.findIndex((p) => samePin(p, pin)), right.findIndex((p) => samePin(p, pin))));
}

/** Source modules | filters | driven modules */
function layoutBlock({ drivers, filters, sources }: Block, typeOf: (filter: DraftFilter) => FilterTypeDef | undefined): Placed {
  const positions: Record<string, XY> = {};
  const driversHeight = columnHeight(drivers.map(moduleHeight));
  const height = Math.max(driversHeight, columnHeight(filters.map((f) => filterHeight(typeOf(f)))), columnHeight(sources.map(moduleHeight)));

  let driverTop = (height - driversHeight) / 2;
  for (const driver of drivers) {
    positions[moduleNodeId(driver.address)] = { x: COLUMN_X.drivers, y: driverTop };
    driverTop += moduleHeight(driver) + GAP;
  }

  const filterTops = placeColumn(
    filters.map((filter) => ({
      id: filterNodeId(filter.key),
      height: filterHeight(typeOf(filter)),
      center: average(
        drivers.flatMap((d) => wiresTo(filter, d.address).map((m) => positions[moduleNodeId(d.address)].y + modulePinOffset(d, m.remote))),
      ),
    })),
    height,
  );
  for (const [id, y] of filterTops) positions[id] = { x: COLUMN_X.filters, y };

  const sourceTops = placeColumn(
    sources.map((source) => ({
      id: moduleNodeId(source.address),
      height: moduleHeight(source),
      center: average(
        filters.flatMap((f) => wiresTo(f, source.address).map((m) => filterTops.get(filterNodeId(f.key))! + filterPinOffset(typeOf(f), m.local))),
      ),
    })),
    height,
  );
  for (const [id, y] of sourceTops) positions[id] = { x: COLUMN_X.sources, y };

  // No empty columns for what this block does not have
  const left = sources.length > 0 ? COLUMN_X.sources : COLUMN_X.filters;
  const right = (drivers.length > 0 ? COLUMN_X.drivers : COLUMN_X.filters) + NODE_WIDTH;
  for (const position of Object.values(positions)) position.x -= left;

  return { positions, width: right - left, height };
}

/** Puts each next item in the shortest column it fits in, the narrowest of those, against the right side so that driven modules line up */
function fillColumns(items: Placed[], widths: number[], gapX: number, gapY: number): Placed {
  const positions: Record<string, XY> = {};
  const columns: Array<{ x: number; width: number; bottom: number }> = [];
  let right = 0;
  for (const width of widths) {
    columns.push({ x: right, width, bottom: 0 });
    right += width + gapX;
  }

  for (const item of items) {
    const column = columns.filter((c) => c.width >= item.width).reduce((a, b) => (b.bottom < a.bottom || (b.bottom === a.bottom && b.width < a.width) ? b : a));
    const x = column.x + column.width - item.width;
    for (const [id, position] of Object.entries(item.positions)) positions[id] = { x: x + position.x, y: column.bottom + position.y };
    column.bottom += item.height + gapY;
  }

  return { positions, width: right - gapX, height: Math.max(...columns.map((c) => c.bottom)) - gapY };
}

function combine(first: Placed, second: Placed, offset: XY): Placed {
  const positions = { ...first.positions };
  for (const [id, { x, y }] of Object.entries(second.positions)) positions[id] = { x: x + offset.x, y: y + offset.y };
  return { positions, width: Math.max(first.width, offset.x + second.width), height: Math.max(first.height, offset.y + second.height) };
}

/** Every sensible set of columns: some as wide as the widest items, the rest as wide as the others need */
function columnChoices(items: Placed[]): number[][] {
  const widest = Math.max(...items.map((i) => i.width));
  const narrow = items.filter((i) => i.width < widest);
  const narrowWidth = Math.max(0, ...narrow.map((i) => i.width));

  const choices: number[][] = [];
  for (let wide = 1; wide <= items.length; wide++) {
    for (let extra = 0; extra <= Math.min(narrow.length, items.length - wide); extra++) {
      choices.push([...new Array<number>(wide).fill(widest), ...new Array<number>(extra).fill(narrowWidth)]);
    }
  }
  return choices;
}

/**
 * One block per driven module, side by side in a grid, so that most wires stay short and within their block.
 * Modules and filters without wires go below, or on the right of a wide canvas. Of the possible layouts, the one that
 * fits a canvas of this shape (width divided by height) at the largest zoom wins.
 */
export function autoLayout(modules: ModuleInfo[], draft: DraftFilter[], filterTypes: FilterTypeDef[], aspect = DEFAULT_ASPECT): Record<string, XY> {
  const typeOf = (filter: DraftFilter): FilterTypeDef | undefined => filterTypes.find((t) => t.type === filter.type);
  const { blocks, unusedModules, unusedFilters } = groupIntoBlocks([...modules].sort((a, b) => a.address - b.address), draft);

  const unused: Placed[] = [
    ...unusedModules.map((m) => ({ id: moduleNodeId(m.address), height: moduleHeight(m) })),
    ...unusedFilters.map((f) => ({ id: filterNodeId(f.key), height: filterHeight(typeOf(f)) })),
  ].map(({ id, height }) => ({ positions: { [id]: { x: 0, y: 0 } }, width: NODE_WIDTH, height }));

  const unusedChoices = unused.map((_, i) => fillColumns(unused, new Array<number>(i + 1).fill(NODE_WIDTH), GAP, GAP));

  const withUnused = (grid: Placed): Placed[] => {
    if (unused.length === 0) return [grid];
    const below = unusedChoices.filter((u) => u.width <= grid.width).at(-1);
    const beside = unusedChoices.find((u) => u.height <= grid.height);
    return [
      ...(below ? [combine(grid, below, { x: 0, y: grid.height + BLOCK_GAP_Y })] : []),
      ...(beside ? [combine(grid, beside, { x: grid.width + BLOCK_GAP_X, y: 0 })] : []),
    ];
  };

  const placedBlocks = blocks.map((b) => layoutBlock(b, typeOf));
  const layouts =
    placedBlocks.length > 0
      ? columnChoices(placedBlocks).flatMap((widths) => withUnused(fillColumns(placedBlocks, widths, BLOCK_GAP_X, BLOCK_GAP_Y)))
      : unusedChoices;
  if (layouts.length === 0) return {};

  const span = ({ width, height }: Placed): number => Math.max(width / aspect, height);
  return layouts.reduce((a, b) => (span(b) < span(a) ? b : a)).positions;
}
