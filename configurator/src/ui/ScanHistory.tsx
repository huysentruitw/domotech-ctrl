import { RefreshCw, ZoomOut } from 'lucide-react';
import { useMemo, useState, type KeyboardEvent, type PointerEvent } from 'react';

import type { DeviceClient } from '../api/device';
import type { ScanMinute } from '../api/model';
import { errorsOf } from '../domain/moduleErrors';
import { axisMax, formatDuration, formatTime, minutesIn, rangeOf, selectRange, stepPath, timeTicks, toColumns, worstMinute, type TimeRange } from '../domain/scanChart';
import { useDeviceData } from './hooks';

const REFRESH_MS = 60_000;

// In units of the SVG, which is as wide as the drawer
const WIDTH = 484;
const LEFT = 36;
const COLUMNS = WIDTH - LEFT - 12; // Leaves room for half a time at the right
const SCANS = { top: 20, height: 80 };
const ERRORS = { top: 134, height: 56 };
const BOTTOM = ERRORS.top + ERRORS.height;
const HEIGHT = BOTTOM + 20;

const MIN_DRAG = 4; // Less is a click

const formatCount = (count: number) => count.toLocaleString('en-US');
const formatAxis = (count: number) => (count >= 10_000 ? `${count / 1000}K` : formatCount(count));
const plural = (count: number, one: string, many: string) => `${formatCount(count)} ${count === 1 ? one : many}`;

const formatPeriod = (range: TimeRange) => `${formatTime(range.from)} – ${formatTime(range.to)}`;

const describeErrors = (minutes: ScanMinute[]) => {
  const sum = (value: (minute: ScanMinute) => number) => minutes.reduce((total, minute) => total + value(minute), 0);
  const errors = sum(errorsOf);
  const detail = errors > 0 ? ` (${plural(sum((m) => m.retries), 'retry', 'retries')}, ${formatCount(sum((m) => m.failures))} without an answer)` : '';
  return `${plural(errors, 'error', 'errors')}${detail}`;
};

interface PlotProps {
  className: string;
  title: string;
  top: number;
  height: number;
  values: Array<number | null>;
}

function Plot({ className, title, top, height, values }: PlotProps) {
  const max = axisMax(Math.max(0, ...values.map((value) => value ?? 0)));
  const toY = (value: number) => height - (value / max) * height;

  return (
    <g className={className} transform={`translate(${LEFT} ${top})`}>
      <text className="scan-title" x={-LEFT} y={-9}>{title}</text>
      {[0, max / 2, max].map((value) => (
        <g key={value}>
          <line className="scan-grid" x1={0} x2={COLUMNS} y1={toY(value)} y2={toY(value)} />
          <text className="scan-tick" x={-6} y={toY(value)} dy="0.32em" textAnchor="end">{formatAxis(value)}</text>
        </g>
      ))}
      <path className="scan-line" d={stepPath(values, toY)} />
    </g>
  );
}

interface ChartsProps {
  minutes: ScanMinute[];
  range: TimeRange;
  isZoomed: boolean;
  onSelect: (range: TimeRange) => void;
  onReset: () => void;
}

function Charts({ minutes, range, isZoomed, onSelect, onReset }: ChartsProps) {
  const [hovered, setHovered] = useState<number | null>(null);
  const [dragStart, setDragStart] = useState<number | null>(null);

  const columns = useMemo(() => toColumns(minutes, range, COLUMNS), [minutes, range]);
  const worst = useMemo(() => columns.map(worstMinute), [columns]);
  // Not those of the worst minute: a minute with few scans has to show too when another one has more errors
  const lowestScans = useMemo(() => columns.map((column) => (column.length > 0 ? Math.min(...column.map((m) => m.scans)) : null)), [columns]);
  const visible = useMemo(() => minutesIn(minutes, range), [minutes, range]);

  const toX = (time: number) => LEFT + ((time - range.from) / (range.to - range.from)) * COLUMNS;
  const columnAt = (event: PointerEvent<SVGSVGElement>) => {
    const { left, width } = event.currentTarget.getBoundingClientRect();
    const column = Math.floor(((event.clientX - left) / width) * WIDTH - LEFT);
    return Math.min(COLUMNS - 1, Math.max(0, column));
  };

  const isDragging = dragStart !== null && hovered !== null && Math.abs(hovered - dragStart) >= MIN_DRAG;
  const selection = isDragging ? selectRange(range, dragStart, hovered, COLUMNS) : null;

  const onPointerDown = (event: PointerEvent<SVGSVGElement>) => {
    if (event.button !== 0) return;
    event.currentTarget.setPointerCapture(event.pointerId);
    setHovered(columnAt(event));
    setDragStart(columnAt(event));
  };
  const onPointerUp = () => {
    setDragStart(null);
    if (selection) onSelect(selection);
  };
  const onPointerCancel = () => {
    setDragStart(null);
    setHovered(null);
  };
  const onKeyDown = (event: KeyboardEvent) => {
    const step = { ArrowLeft: -1, ArrowRight: 1 }[event.key];
    if (!step) return;
    event.preventDefault();
    setHovered((column) => Math.min(COLUMNS - 1, Math.max(0, (column ?? COLUMNS) + step)));
  };

  const minute = hovered === null ? null : worst[hovered];
  const averageScans = Math.round(visible.reduce((total, m) => total + m.scans, 0) / visible.length);
  const readout = selection
    ? { time: formatPeriod(selection), text: 'release to zoom in' }
    : minute
      ? { time: formatTime(minute.endedAt - 60_000), text: `${plural(minute.scans, 'scan', 'scans')}, ${describeErrors([minute])}` }
      : { time: isZoomed ? formatPeriod(range) : `Last ${formatDuration(range)}`, text: `${formatCount(averageScans)} scans per minute, ${describeErrors(visible)}` };

  return (
    <>
      <p className="scan-readout" aria-live="polite"><b>{readout.time}</b> {readout.text}</p>
      <svg
        className="scan-charts"
        viewBox={`0 0 ${WIDTH} ${HEIGHT}`}
        role="img"
        aria-label="Scans and errors per minute. Use the arrow keys to read the values."
        tabIndex={0}
        onPointerDown={onPointerDown}
        onPointerMove={(event) => setHovered(columnAt(event))}
        onPointerUp={onPointerUp}
        onPointerCancel={onPointerCancel}
        onPointerLeave={() => dragStart === null && setHovered(null)}
        onDoubleClick={onReset}
        onKeyDown={onKeyDown}
        onBlur={() => setHovered(null)}
      >
        <Plot className="scan-scans" title="Scans per minute" {...SCANS} values={lowestScans} />
        <Plot className="scan-errors" title="Errors per minute" {...ERRORS} values={worst.map((m) => m && errorsOf(m))} />
        {timeTicks(range).map(({ time, label }) => (
          <text key={time} className="scan-tick" x={toX(time)} y={BOTTOM + 15} textAnchor="middle">{label}</text>
        ))}
        {selection && <rect className="scan-selection" x={toX(selection.from)} width={toX(selection.to) - toX(selection.from)} y={SCANS.top} height={BOTTOM - SCANS.top} />}
        {hovered !== null && !selection && <line className="scan-crosshair" x1={LEFT + hovered + 0.5} x2={LEFT + hovered + 0.5} y1={SCANS.top} y2={BOTTOM} />}
      </svg>
    </>
  );
}

const loadScanHistory = (client: DeviceClient) => client.getScanHistory();

export function ScanHistory() {
  const { data: minutes, error, loading, refresh } = useDeviceData(loadScanHistory, REFRESH_MS);
  const [zoom, setZoom] = useState<TimeRange | null>(null);

  if (!minutes && !error) return null; // Still loading, or the firmware does not have it yet

  // After a restart of the controller, there is nothing left of what was zoomed in on
  const isZoomed = zoom !== null && minutes !== null && minutesIn(minutes, zoom).length > 0;
  const range = isZoomed ? zoom : rangeOf(minutes ?? []);

  return (
    <section className="panel-section">
      <div className="section-title-row">
        <h2>Scanning</h2>
        {isZoomed && (
          <button className="icon-button" onClick={() => setZoom(null)} title="Show everything">
            <ZoomOut size={14} />
          </button>
        )}
        <button className="icon-button" onClick={() => void refresh()} title="Refresh">
          <RefreshCw size={14} className={loading ? 'spin' : undefined} />
        </button>
      </div>
      {error && <p className="error-text">{error}</p>}
      {minutes && !range && <p className="hint">Nothing yet: the controller has been running for less than a minute.</p>}
      {minutes && range && (
        <>
          <Charts minutes={minutes} range={range} isZoomed={isZoomed} onSelect={setZoom} onReset={() => setZoom(null)} />
          <p className="hint">
            How often the modules are polled, for at most 24 hours since the controller started. Many errors point to a bad cable or connector. Drag to zoom in, double-click to see everything.
          </p>
        </>
      )}
    </section>
  );
}
