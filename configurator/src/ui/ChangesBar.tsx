import { Check, ChevronUp, CirclePlus, CircleMinus, PenLine, RotateCcw, Tag, Upload } from 'lucide-react';
import { useEffect, useState } from 'react';

import { pinKey } from '../api/model';
import { changeKey, useStore } from '../state/store';
import { useChanges, useProblems } from './hooks';
import { filterTypeLabel, moduleTypeLabel, settingLabel, unitLabel } from './labels';

const describeName = (what: string, name: string): string => `${what} ${name ? `“${name}”` : 'unnamed'}`;

export function ChangesBar() {
  const changes = useChanges();
  const problems = useProblems();
  const busy = useStore((s) => s.busy);
  const progress = useStore((s) => s.applyProgress);
  const applyErrors = useStore((s) => s.applyErrors);
  const applyChanges = useStore((s) => s.applyChanges);
  const discardChanges = useStore((s) => s.discardChanges);
  const ask = useStore((s) => s.ask);
  const [expanded, setExpanded] = useState(false);

  const blocked = problems.size > 0;
  const canApply = changes.length > 0 && !blocked && !busy;

  useEffect(() => {
    const onKeyDown = (event: KeyboardEvent) => {
      if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === 's') {
        event.preventDefault();
        if (canApply) void applyChanges();
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [canApply, applyChanges]);

  if (changes.length === 0 && !progress) return null;

  const discard = async () => {
    const confirmed = await ask({
      title: 'Discard your changes?',
      body: `This throws away ${changes.length} unapplied change${changes.length === 1 ? '' : 's'} and goes back to what the controller has.`,
      confirmLabel: 'Discard',
      danger: true,
    });
    if (confirmed) await discardChanges();
  };

  return (
    <div className={`changes-bar${expanded ? ' expanded' : ''}`}>
      {expanded && (
        <ul className="change-list">
          {changes.map((change) => {
            const key = changeKey(change);
            const error = applyErrors[key];
            const problem = change.kind === 'create' || change.kind === 'update' ? problems.get(change.filter.key)?.[0] : undefined;
            return (
              <li key={key} className={`change ${change.kind}`}>
                {change.kind === 'module' && (change.settings || change.irCodes ? <PenLine size={15} /> : <Tag size={15} />)}
                {change.kind === 'create' && <CirclePlus size={15} />}
                {change.kind === 'update' && <PenLine size={15} />}
                {change.kind === 'remove' && <CircleMinus size={15} />}
                <span className="change-text">
                  {change.kind === 'module' && (
                    <>
                      {change.settings || change.irCodes ? 'Update ' : change.rename ? 'Name ' : 'Name pins of '}<b>{moduleTypeLabel(change.moduleType)} A{change.address}</b>:{' '}
                      {[
                        ...(change.rename ? [describeName('module', change.rename.to)] : []),
                        ...(change.settings ?? []).map((s) => `${settingLabel(s.name).toLowerCase()} ${s.to} ${unitLabel(s.unit)}`),
                        ...(change.irCodes ? [`${change.irCodes.length} IR code${change.irCodes.length === 1 ? '' : 's'}`] : []),
                        ...change.renames.map((r) => describeName(pinKey(r.pin), r.to)),
                      ].join(', ')}
                    </>
                  )}
                  {change.kind === 'create' && <>Create <b>{change.filter.name}</b> ({filterTypeLabel(change.filter.type)}, {change.filter.connections.length} wire{change.filter.connections.length === 1 ? '' : 's'})</>}
                  {change.kind === 'update' && <>Update <b>{change.filter.name}</b> ({filterTypeLabel(change.filter.type)}): {change.details.join(', ')}</>}
                  {change.kind === 'remove' && <>Remove <b>{change.original.name}</b> ({filterTypeLabel(change.original.type)})</>}
                  {(error || problem) && <span className="change-error">{error ?? problem}</span>}
                </span>
              </li>
            );
          })}
        </ul>
      )}

      <div className="changes-summary">
        {progress ? (
          <>
            <span className="spinner" />
            <span className="changes-count">{progress.current ?? 'Applying'}…</span>
            <span className="progress-track"><span className="progress-fill" style={{ width: `${(progress.done / progress.total) * 100}%` }} /></span>
          </>
        ) : (
          <>
            <button className="changes-toggle" onClick={() => setExpanded(!expanded)} title={expanded ? 'Hide the changes' : 'Show the changes'}>
              <ChevronUp size={16} className={expanded ? 'flip' : undefined} />
              <span className="changes-count">
                {changes.length} unapplied change{changes.length === 1 ? '' : 's'}
              </span>
              {blocked && <span className="blocked-hint">· fix {problems.size} filter{problems.size === 1 ? '' : 's'} first</span>}
            </button>
            <button className="button ghost" onClick={discard} disabled={!!busy}>
              <RotateCcw size={15} /> Discard
            </button>
            <button className="button primary" onClick={() => void applyChanges()} disabled={!canApply} title="Ctrl+S">
              {blocked ? <Check size={15} /> : <Upload size={15} />} Apply
            </button>
          </>
        )}
      </div>
    </div>
  );
}
