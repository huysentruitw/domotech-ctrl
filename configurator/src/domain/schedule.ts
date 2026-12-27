import type { ScheduleEntry } from '../api/model';

// MaxEntries of WeeklySchedule in the firmware
export const MAX_SCHEDULE_ENTRIES = 32;

export const DAY_NAMES = ['Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday', 'Sunday'];

export function validateSchedule(schedule: ScheduleEntry[], values: string[]): string[] {
  const problems = new Set<string>();
  if (schedule.length > MAX_SCHEDULE_ENTRIES) problems.add(`At most ${MAX_SCHEDULE_ENTRIES} times in a schedule`);

  const taken = new Set<string>();
  for (const { days, time, value } of schedule) {
    if (!values.includes(value)) problems.add(`${value} is not possible in the schedule, only ${values.join(' or ')}`);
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

/** Continues where the last entry stopped: the same days, two hours later, at the next value */
export function suggestEntry(schedule: ScheduleEntry[], filterType: string, values: string[]): ScheduleEntry {
  const last = schedule.at(-1);
  if (!last) {
    // Every day for a light: with only weekdays, what it is on Friday evening would last all weekend
    const days = filterType === 'Climate' ? [1, 2, 3, 4, 5] : [1, 2, 3, 4, 5, 6, 7];
    return { days, time: '06:00', value: values[0] };
  }

  const [hours = 0, minutes = '00'] = last.time === '' ? [] : [Number(last.time.slice(0, 2)), last.time.slice(3)];
  return {
    days: [...last.days],
    time: `${String((hours + 2) % 24).padStart(2, '0')}:${minutes}`,
    value: values[(values.indexOf(last.value) + 1) % values.length],
  };
}
