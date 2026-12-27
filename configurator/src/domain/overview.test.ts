import { describe, expect, it } from 'vitest';

import { parseConnections } from '../api/model';
import type { DraftFilter } from './draft';
import { groupByType, highlightConnected, search, type SearchEntry } from './overview';

const entry = (nodeId: string, name: string, keywords: string[] = [], pinNames: string[] = []): SearchEntry => ({ nodeId, name, keywords, pinNames });

const filter = (key: string, connections: string, extra: Partial<DraftFilter> = {}): DraftFilter => ({
  key,
  name: key,
  type: 'Light',
  connections: connections ? parseConnections(connections)! : [],
  settings: {},
  ...extra,
});

describe('search', () => {
  const entries = [
    entry('m:5', 'Fuse box', ['Relays', 'A5'], ['Kitchen', 'Kitchen spots', 'Hall']),
    entry('m:6', 'Fuse box', ['Dimmer', 'A6'], ['Living']),
    entry('f:a', 'Kitchen', ['Light']),
    entry('f:b', 'Café', ['Dimmer']),
  ];
  const ids = (query: string) => search(entries, query).map((match) => match.nodeId);

  it('finds nothing without a query', () => {
    expect(search(entries, '  ')).toEqual([]);
  });

  it('ignores case and accents', () => {
    expect(ids('CAFE')).toEqual(['f:b']);
    expect(ids('café')).toEqual(['f:b']);
  });

  it('puts matches on the name before those on a pin', () => {
    expect(search(entries, 'kitchen')).toEqual([
      { nodeId: 'f:a', pinNames: [] },
      { nodeId: 'm:5', pinNames: ['Kitchen', 'Kitchen spots'] },
    ]);
  });

  it('tells modules with the same name apart by type or address', () => {
    expect(ids('fuse dimmer')).toEqual(['m:6']);
    expect(ids('a5')).toEqual(['m:5']);
  });

  it('combines the name of a pin with that of its module', () => {
    expect(search(entries, 'hall fuse')).toEqual([{ nodeId: 'm:5', pinNames: ['Hall'] }]);
    expect(ids('hall dimmer')).toEqual([]);
  });

  it('needs every word', () => {
    expect(ids('kitchen garden')).toEqual([]);
  });
});

describe('highlightConnected', () => {
  const draft = [
    filter('a', 'I0=A3:O0,O0=A5:I0'),
    filter('b', 'I0=A3:O1,O0=A6:I0'),
    filter('new', ''),
    filter('group', 'I0=A7:O0', { type: 'Group', members: ['a'] }),
  ];
  const lit = (nodes: string[], edges: string[] = []) => {
    const highlight = highlightConnected(nodes, edges, draft);
    return highlight && { nodes: [...highlight.nodeIds].sort(), edges: [...highlight.edgeIds].sort() };
  };

  it('fades nothing without a selection', () => {
    expect(lit([])).toBeNull();
  });

  it('fades nothing around a filter without wires', () => {
    expect(lit(['f:new'])).toBeNull();
  });

  it('keeps the filters of a module, but not their other modules', () => {
    expect(lit(['m:3'])).toEqual({ nodes: ['f:a', 'f:b', 'm:3'], edges: ['a|I0=A3:O0', 'b|I0=A3:O1'] });
  });

  it('keeps the modules and groups of a filter', () => {
    expect(lit(['f:a'])).toEqual({ nodes: ['f:a', 'f:group', 'm:3', 'm:5'], edges: ['a|I0=A3:O0', 'a|O0=A5:I0'] });
  });

  it('keeps the members of a group', () => {
    expect(lit(['f:group'])).toEqual({ nodes: ['f:a', 'f:group', 'm:7'], edges: ['group|I0=A7:O0'] });
  });

  it('keeps both ends of a wire', () => {
    expect(lit([], ['b|O0=A6:I0'])).toEqual({ nodes: ['f:b', 'm:6'], edges: ['b|O0=A6:I0'] });
  });

  it('ignores a selected wire that is gone', () => {
    expect(lit([], ['b|O0=A6:I9'])).toBeNull();
  });
});

describe('groupByType', () => {
  it('follows the order of the types and sorts by name', () => {
    const draft = [filter('Room 10', ''), filter('Room 2', ''), filter('Heating', '', { type: 'Climate' }), filter('Odd', '', { type: 'Unknown' })];
    expect(groupByType(draft, ['Climate', 'Switch', 'Light']).map((g) => [g.type, g.filters.map((f) => f.name)])).toEqual([
      ['Climate', ['Heating']],
      ['Light', ['Room 2', 'Room 10']],
      ['Unknown', ['Odd']],
    ]);
  });
});
