import { Plus, X } from 'lucide-react';

import type { ScheduleEntry } from '../api/model';
import type { DraftFilter } from '../domain/draft';
import { DAY_NAMES, MAX_SCHEDULE_ENTRIES, suggestEntry, toggleDay } from '../domain/schedule';
import { useStore } from '../state/store';

function ScheduleRow({ entry, onChange, onRemove }: { entry: ScheduleEntry; onChange: (entry: ScheduleEntry) => void; onRemove: () => void }) {
  return (
    <li className="schedule-row">
      <input type="time" aria-label="Time" value={entry.time} onChange={(event) => onChange({ ...entry, time: event.target.value })} />
      <select aria-label="Preset" value={entry.preset} onChange={(event) => onChange({ ...entry, preset: event.target.value as ScheduleEntry['preset'] })}>
        <option>Day</option>
        <option>Night</option>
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

export function ScheduleField({ filter }: { filter: DraftFilter }) {
  const draft = useStore((s) => s.draft);
  const setFilterSchedule = useStore((s) => s.setFilterSchedule);
  const schedule = filter.schedule ?? [];
  const sources = draft.filter((f) => f.key !== filter.key && f.schedule?.length).sort((a, b) => a.name.localeCompare(b.name));
  const change = (entries: ScheduleEntry[]) => setFilterSchedule(filter.key, entries);

  return (
    <div className="field">
      <span className="field-label">Schedule <span className="count">{schedule.length}</span></span>
      <span className="field-hint">
        Used while the room is on Auto, which you choose in Home Assistant or with a button on the Auto pin. Heating starts at the
        time you set, so allow time to warm up.
      </span>
      <ul className="schedule">
        {schedule.map((entry, index) => (
          <ScheduleRow
            key={index}
            entry={entry}
            onChange={(changed) => change(schedule.with(index, changed))}
            onRemove={() => change(schedule.toSpliced(index, 1))}
          />
        ))}
      </ul>
      <button className="button block" onClick={() => change([...schedule, suggestEntry(schedule)])} disabled={schedule.length >= MAX_SCHEDULE_ENTRIES}>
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
          {sources.map((source) => <option key={source.key} value={source.key}>{source.name}</option>)}
        </select>
      )}
    </div>
  );
}
