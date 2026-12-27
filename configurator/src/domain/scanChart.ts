import type { ScanMinute } from '../api/model';

const MINUTE = 60_000;

/** In milliseconds since 1970 */
export interface TimeRange {
  from: number;
  to: number;
}

export interface Tick {
  time: number;
  label: string;
}

export const errorsOf = (minute: ScanMinute): number => minute.retries + minute.failures;

/** From the start of the first minute to the end of the last, null without any */
export function rangeOf(minutes: ScanMinute[]): TimeRange | null {
  if (minutes.length === 0) return null;
  return { from: minutes[0].endedAt - MINUTE, to: minutes[minutes.length - 1].endedAt };
}

export const minutesIn = (minutes: ScanMinute[], range: TimeRange): ScanMinute[] =>
  minutes.filter((minute) => minute.endedAt > range.from && minute.endedAt - MINUTE < range.to);

/** Divides a range in columns of a pixel each. A long range has several minutes in a column, a short one the same minute in several columns */
export function toColumns(minutes: ScanMinute[], range: TimeRange, count: number): ScanMinute[][] {
  const columns: ScanMinute[][] = Array.from({ length: count }, () => []);
  const columnsPerMs = count / (range.to - range.from);
  for (const minute of minutesIn(minutes, range)) {
    const start = Math.max(0, Math.floor((minute.endedAt - MINUTE - range.from) * columnsPerMs));
    const end = Math.min(count, Math.max(start + 1, Math.floor((minute.endedAt - range.from) * columnsPerMs)));
    for (let i = start; i < end; i++) columns[i].push(minute);
  }
  return columns;
}

/** What a column shows: an average would hide a single bad minute */
export function worstMinute(minutes: ScanMinute[]): ScanMinute | null {
  if (minutes.length === 0) return null;
  return minutes.reduce((worst, minute) => {
    const difference = errorsOf(minute) - errorsOf(worst);
    return difference > 0 || (difference === 0 && minute.scans < worst.scans) ? minute : worst;
  });
}

/** Whole minutes only, so the first and last are not cut off */
export function selectRange(range: TimeRange, startColumn: number, endColumn: number, count: number): TimeRange {
  const msPerColumn = (range.to - range.from) / count;
  const first = Math.min(startColumn, endColumn);
  const last = Math.max(startColumn, endColumn) + 1;
  return {
    from: Math.max(range.from, range.from + Math.floor((first * msPerColumn) / MINUTE) * MINUTE),
    to: Math.min(range.to, range.from + Math.ceil((last * msPerColumn) / MINUTE) * MINUTE),
  };
}

/** The lowest round number that fits the highest value and has a whole number halfway */
export function axisMax(highest: number): number {
  for (let scale = 1; ; scale *= 10) {
    const max = [2, 4, 6, 8, 10].map((n) => n * scale).find((n) => n >= highest);
    if (max !== undefined) return max;
  }
}

/** An SVG path with a step for each column; a column without a value leaves a gap */
export function stepPath(values: Array<number | null>, toY: (value: number) => number): string {
  let path = '';
  values.forEach((value, i) => {
    if (value === null) return;
    const previous = values[i - 1] ?? null;
    if (previous === null) path += `M${i} ${toY(value)}`;
    else if (previous !== value) path += `V${toY(value)}`;
    if (values[i + 1] !== value) path += `H${i + 1}`;
  });
  return path;
}

export const formatTime = (time: number): string => {
  const date = new Date(time);
  return `${String(date.getHours()).padStart(2, '0')}:${String(date.getMinutes()).padStart(2, '0')}`;
};

export function formatDuration(range: TimeRange): string {
  const total = Math.round((range.to - range.from) / MINUTE);
  const hours = Math.floor(total / 60);
  return [hours > 0 && `${hours} h`, (total % 60 > 0 || hours === 0) && `${total % 60} min`].filter(Boolean).join(' ');
}

const TICK_STEPS_IN_MINUTES = [1, 2, 5, 10, 15, 30, 60, 120, 180, 360];
const MAX_TICKS = 6;

/** At round times of the day, in the time zone of the browser */
export function timeTicks(range: TimeRange): Tick[] {
  const step = MINUTE * (TICK_STEPS_IN_MINUTES.find((minutes) => (range.to - range.from) / (minutes * MINUTE) <= MAX_TICKS) ?? 360);
  const offset = new Date(range.from).getTimezoneOffset() * MINUTE;
  const ticks: Tick[] = [];
  for (let time = Math.ceil((range.from - offset) / step) * step + offset; time <= range.to; time += step) {
    ticks.push({ time, label: formatTime(time) });
  }
  return ticks;
}
