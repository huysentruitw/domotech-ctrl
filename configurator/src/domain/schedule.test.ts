import { describe, expect, it } from 'vitest';

import { formatSchedule, parseSchedule } from '../api/model';
import { MAX_SCHEDULE_ENTRIES, suggestEntry, toggleDay, validateSchedule } from './schedule';

const PRESETS = ['Day', 'Night'];
const schedule = (text: string) => parseSchedule(text)!;

describe('validateSchedule', () => {
  it('accepts what the firmware accepts', () => {
    expect(validateSchedule([], PRESETS)).toEqual([]);
    expect(validateSchedule(schedule('12345 05:45 Day,12345 08:00 Night,67 05:45 Day'), PRESETS)).toEqual([]);
  });

  it('refuses a value of another type of filter', () => {
    expect(validateSchedule(schedule('1 05:45 Enabled'), PRESETS)).toEqual(['Enabled is not possible in the schedule, only Day or Night']);
  });

  it('wants a time and at least one day', () => {
    expect(validateSchedule([{ days: [], time: '05:45', value: 'Day' }], PRESETS)).toEqual(['Pick at least one day for 05:45 in the schedule']);
    expect(validateSchedule([{ days: [1], time: '', value: 'Day' }, { days: [1], time: '', value: 'Day' }], PRESETS)).toEqual(['Fill in every time in the schedule']);
  });

  it('refuses two entries at the same moment', () => {
    expect(validateSchedule(schedule('12345 05:45 Day,56 05:45 Night'), PRESETS)).toEqual(['Friday 05:45 is in the schedule twice']);
  });

  it('limits the number of entries', () => {
    const entries = Array.from({ length: MAX_SCHEDULE_ENTRIES + 1 }, (_, i) => schedule(`1 00:${String(i).padStart(2, '0')} Day`)[0]);
    expect(validateSchedule(entries.slice(1), PRESETS)).toEqual([]);
    expect(validateSchedule(entries, PRESETS)).toEqual(['At most 32 times in a schedule']);
  });
});

describe('toggleDay', () => {
  it('adds and removes a day, in the order of the week', () => {
    const [entry] = schedule('15 05:45 Day');
    expect(formatSchedule([toggleDay(entry, 3)])).toBe('135 05:45 Day');
    expect(formatSchedule([toggleDay(entry, 1)])).toBe('5 05:45 Day');
  });
});

describe('suggestEntry', () => {
  const suggested = (text: string, type = 'Climate', values = PRESETS) => formatSchedule([suggestEntry(schedule(text), type, values)]);

  it('starts with a warm morning on weekdays', () => {
    expect(suggested('')).toBe('12345 06:00 Day');
  });

  it('ends what the last entry started', () => {
    expect(suggested('67 08:30 Day')).toBe('67 10:30 Night');
    expect(suggested('67 23:00 Night')).toBe('67 01:00 Day');
  });

  it('starts with every day for a light, and uses its values', () => {
    const values = ['Enabled', 'Disabled'];
    expect(suggested('', 'Light', values)).toBe('1234567 06:00 Enabled');
    expect(suggested('67 22:00 Enabled', 'Light', values)).toBe('67 00:00 Disabled');
  });
});
