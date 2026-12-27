import type { ScheduleEntry } from '../api/model';

// MaxEntries of ClimateSchedule in the firmware
export const MAX_SCHEDULE_ENTRIES = 32;

export const DAY_NAMES = ['Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday', 'Sunday'];

export function validateSchedule(schedule: ScheduleEntry[]): string[] {
  const problems = new Set<string>();
  if (schedule.length > MAX_SCHEDULE_ENTRIES) problems.add(`At most ${MAX_SCHEDULE_ENTRIES} times in a schedule`);

  const taken = new Set<string>();
  for (const { days, time } of schedule) {
    if (time === '') problems.add('Fill in every time in the schedule');
    if (days.length === 0) problems.add(`Pick at least one day${time && ` for ${time}`} in the schedule`);

    for (const day of time === '' ? [] : days) {
      const moment = `${DAY_NAMES[day - 1]} ${time}`;
      if (taken.has(moment)) problems.add(`${moment} is in the schedule twice`);
      taken.add(moment);
    }
  }
  return [...problems];
}

export const toggleDay = (entry: ScheduleEntry, day: number): ScheduleEntry => ({
  ...entry,
  days: entry.days.includes(day) ? entry.days.filter((d) => d !== day) : [...entry.days, day].sort(),
});

/** Continues where the last entry stopped: the same days, two hours later, at the other preset */
export function suggestEntry(schedule: ScheduleEntry[]): ScheduleEntry {
  const last = schedule.at(-1);
  if (!last) return { days: [1, 2, 3, 4, 5], time: '06:00', preset: 'Day' };

  const [hours = 0, minutes = '00'] = last.time === '' ? [] : [Number(last.time.slice(0, 2)), last.time.slice(3)];
  return {
    days: [...last.days],
    time: `${String((hours + 2) % 24).padStart(2, '0')}:${minutes}`,
    preset: last.preset === 'Day' ? 'Night' : 'Day',
  };
}
