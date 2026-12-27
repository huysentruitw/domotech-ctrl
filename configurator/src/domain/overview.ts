import { edgeId, filterNodeId, moduleNodeId, type DraftFilter } from './draft';

/** A filter or module that can be found */
export interface SearchEntry {
  nodeId: string;
  name: string;
  /** What else it is known by, such as its type and address */
  keywords: string[];
  pinNames: string[];
}

export interface SearchMatch {
  nodeId: string;
  /** The pins that made it match, or that match as well */
  pinNames: string[];
}

/** So that "cafe" also finds "Café" */
const normalize = (text: string): string => text.normalize('NFD').replace(/\p{Diacritic}/gu, '').toLowerCase();

/**
 * Finds what contains every word of the query, in any order. A pin is found by its own name together with that of its
 * module: "garage door" finds the pin "Door" of the module "Garage". Matches on the name itself come first.
 */
export function search(entries: SearchEntry[], query: string): SearchMatch[] {
  const words = normalize(query).split(/\s+/).filter(Boolean);
  if (words.length === 0) return [];

  const inName: SearchMatch[] = [];
  const elsewhere: SearchMatch[] = [];
  for (const entry of entries) {
    const name = normalize(entry.name);
    const own = [name, ...entry.keywords.map(normalize)].join(' ');
    const pinNames = entry.pinNames.filter((pinName) => {
      const pin = normalize(pinName);
      return words.some((word) => pin.includes(word)) && words.every((word) => pin.includes(word) || own.includes(word));
    });

    const match = { nodeId: entry.nodeId, pinNames: [...new Set(pinNames)] };
    if (words.every((word) => name.includes(word))) inName.push(match);
    else if (pinNames.length > 0 || words.every((word) => own.includes(word))) elsewhere.push(match);
  }

  return [...inName, ...elsewhere];
}

/** What stays bright while the rest of the canvas fades */
export interface Highlight {
  nodeIds: ReadonlySet<string>;
  edgeIds: ReadonlySet<string>;
}

/**
 * The selected nodes and wires with everything directly connected to them; a group is connected to its members. Null when
 * nothing should fade: without a selection, or when it is not connected to anything, such as a filter that was just added.
 */
export function highlightConnected(selectedNodeIds: string[], selectedEdgeIds: string[], draft: DraftFilter[]): Highlight | null {
  const selected = new Set([...selectedNodeIds, ...selectedEdgeIds]);
  const nodeIds = new Set(selectedNodeIds);
  const edgeIds = new Set<string>();
  let connected = false;

  for (const filter of draft) {
    const filterId = filterNodeId(filter.key);
    for (const mapping of filter.connections) {
      const moduleId = moduleNodeId(mapping.address);
      const wireId = edgeId(filter.key, mapping);
      if (![filterId, moduleId, wireId].some((id) => selected.has(id))) continue;
      nodeIds.add(filterId).add(moduleId);
      edgeIds.add(wireId);
      connected = true;
    }
    for (const memberId of (filter.members ?? []).map(filterNodeId)) {
      if (!selected.has(filterId) && !selected.has(memberId)) continue;
      nodeIds.add(filterId).add(memberId);
      connected = true;
    }
  }

  return connected ? { nodeIds, edgeIds } : null;
}

/** Filters per type, in the order of the types, sorted by name. Types without filters are left out. */
export function groupByType(draft: DraftFilter[], typeOrder: string[]): Array<{ type: string; filters: DraftFilter[] }> {
  const types = [...new Set([...typeOrder, ...draft.map((f) => f.type)])];
  return types
    .map((type) => ({
      type,
      filters: draft.filter((f) => f.type === type).sort((a, b) => a.name.localeCompare(b.name, undefined, { numeric: true })),
    }))
    .filter(({ filters }) => filters.length > 0);
}
