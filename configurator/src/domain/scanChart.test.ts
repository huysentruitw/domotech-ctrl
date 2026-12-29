import { describe, expect, it } from 'vitest';

import type { ScanMinute } from '../api/model';
import { axisMax, formatDuration, formatTime, minutesIn, rangeOf, selectRange, stepPath, timeTicks, toColumns, worstMinute } from './scanChart';

const MINUTE = 60_000;
const START = new Date(2026, 5, 1, 12, 0).getTime();

const minute = (index: number, values: Partial<ScanMinute> = {}): ScanMinute => ({ endedAt: START + (index + 1) * MINUTE, scans: 100, retries: 0, failures: 0, ...values });
const minutes = (count: number) => Array.from({ length: count }, (_, i) => minute(i));

describe('the time range', () => {
  it('covers the first and last minute completely', () => {
    expect(rangeOf(minutes(3))).toEqual({ from: START, to: START + 3 * MINUTE });
    expect(rangeOf([])).toBeNull();
  });

  it('has the minutes that are at least partly in it', () => {
    const found = minutesIn(minutes(5), { from: START + MINUTE, to: START + 2.5 * MINUTE });
    expect(found).toEqual([minute(1), minute(2)]);
  });
});

describe('columns', () => {
  it('get several minutes when there are more minutes than columns', () => {
    const all = minutes(6);
    expect(toColumns(all, rangeOf(all)!, 3)).toEqual([all.slice(0, 2), all.slice(2, 4), all.slice(4, 6)]);
  });

  it('share a minute when there are more columns than minutes', () => {
    const [a, b] = minutes(2);
    expect(toColumns([a, b], rangeOf([a, b])!, 4)).toEqual([[a], [a], [b], [b]]);
  });

  it('do not lose a minute, whatever the width', () => {
    const all = minutes(1440);
    for (const count of [100, 437, 1000, 1441]) {
      const shown = new Set(toColumns(all, rangeOf(all)!, count).flat());
      expect(shown.size).toBe(all.length);
    }
  });

  it('are filled without gaps when zoomed in', () => {
    const all = minutes(7);
    expect(toColumns(all, rangeOf(all)!, 440).every((column) => column.length > 0)).toBe(true);
  });

  it('show the minute with the most errors, then the one with the fewest scans', () => {
    const bad = minute(1, { retries: 1, failures: 2 });
    const slow = minute(2, { scans: 50 });
    expect(worstMinute([minute(0), bad, slow])).toBe(bad);
    expect(worstMinute([minute(0), slow])).toBe(slow);
    expect(worstMinute([])).toBeNull();
  });
});

describe('zooming in', () => {
  const range = { from: START, to: START + 100 * MINUTE };

  it('selects whole minutes, in either direction', () => {
    const expected = { from: START + 10 * MINUTE, to: START + 21 * MINUTE };
    expect(selectRange(range, 21, 41, 200)).toEqual(expected);
    expect(selectRange(range, 41, 21, 200)).toEqual(expected);
  });

  it('stays within the range', () => {
    expect(selectRange(range, 0, 199, 200)).toEqual(range);
  });
});

describe('the axes', () => {
  it('end at a round number with a whole number halfway', () => {
    expect([0, 1, 3, 5, 7, 9, 11, 9_500, 12_300].map(axisMax)).toEqual([2, 2, 4, 6, 8, 10, 20, 10_000, 20_000]);
  });

  it('have ticks at round times', () => {
    expect(timeTicks({ from: START + 7 * MINUTE, to: START + 50 * MINUTE }).map((tick) => tick.label)).toEqual(['12:10', '12:20', '12:30', '12:40', '12:50']);
    expect(timeTicks({ from: START, to: START + 1440 * MINUTE }).map((tick) => tick.label)).toEqual(['12:00', '18:00', '00:00', '06:00', '12:00']);
  });

  it('show times in 24 hours', () => {
    expect(formatTime(START + 65 * MINUTE)).toBe('13:05');
  });
});

describe('the length of the range', () => {
  it('is in hours and minutes', () => {
    const lasting = (count: number) => formatDuration({ from: START, to: START + count * MINUTE });
    expect([1440, 200, 5].map(lasting)).toEqual(['24 h', '3 h 20 min', '5 min']);
  });
});

describe('the line', () => {
  it('steps from value to value and leaves gaps', () => {
    expect(stepPath([5, 5, 3, null, 1], (value) => 10 - value)).toBe('M0 5H2V7H3M4 9H5');
  });
});
