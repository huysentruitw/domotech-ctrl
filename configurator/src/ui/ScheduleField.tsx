import { Plus, X } from 'lucide-react';

import type { ScheduleEntry } from '../api/model';
import { scheduleSources, type DraftFilter } from '../domain/draft';
import { DAY_NAMES, MAX_SCHEDULE_ENTRIES, suggestEntry, toggleDay } from '../domain/schedule';
import { useStore } from '../state/store';
import { filterLabel, scheduleHint, scheduleLabel } from './labels';

interface ScheduleRowProps {
  entry: ScheduleEntry;
  values: string[];
  onChange: (entry: ScheduleEntry) => void;
  onRemove: () => void;
}

function ScheduleRow({ entry, values, onChange, onRemove }: ScheduleRowProps) {
  return (
    <li className="schedule-row">
      <input type="time" aria-label="Time" value={entry.time} onChange={(event) => onChange({ ...entry, time: event.target.value })} />
      <select aria-label="From then on" value={entry.value} onChange={(event) => onChange({ ...entry, value: event.target.value })}>
        {values.map((value) => <option key={value}>{value}</option>)}
      </select>
      <button className="icon-button" onClick={onRemove} title="Remove this time">
        <X size={14} />
      </button>
      <div className="schedule-days">
        {DAY_NAMES.map((name, index) => (
          <button key={name} aria-label={name} title={name} aria-pressed={entry.days.includes(index + 1)} onClick={() => onChange(toggleDay(entry, index + 1))}>
            {name.slice(0, 2)}
          </button>
        ))}
      </div>
    </li>
  );
}

export function ScheduleField({ filter, values }: { filter: DraftFilter; values: string[] }) {
  const draft = useStore((s) => s.draft);
  const filterTypes = useStore((s) => s.filterTypes);
  const setFilterSchedule = useStore((s) => s.setFilterSchedule);
  const schedule = filter.schedule ?? [];
  const sources = scheduleSources(draft, filter, filterTypes);
  const change = (entries: ScheduleEntry[]) => setFilterSchedule(filter.key, entries);

  return (
    <div className="field">
      <span className="field-label">{scheduleLabel(filter.type)} <span className="count">{schedule.length}</span></span>
      <span className="field-hint">{scheduleHint(filter.type)}</span>
      <ul className="schedule">
        {schedule.map((entry, index) => (
          <ScheduleRow
            key={index}
            entry={entry}
            values={values}
            onChange={(changed) => change(schedule.with(index, changed))}
            onRemove={() => change(schedule.toSpliced(index, 1))}
          />
        ))}
      </ul>
      <button className="button block" onClick={() => change([...schedule, suggestEntry(schedule, filter.type, values)])} disabled={schedule.length >= MAX_SCHEDULE_ENTRIES}>
        <Plus size={15} /> Add a time
      </button>
      {sources.length > 0 && (
        <select
          className="schedule-copy"
          aria-label="Copy the schedule of another filter"
          value=""
          onChange={(event) => change(draft.find((f) => f.key === event.target.value)?.schedule ?? schedule)}
        >
          <option value="" disabled>Copy from…</option>
          {sources.map((source) => <option key={source.key} value={source.key}>{filterLabel(source)}</option>)}
        </select>
      )}
    </div>
  );
}
