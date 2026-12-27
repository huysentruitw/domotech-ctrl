import { Printer, X } from 'lucide-react';
import { useEffect, useMemo } from 'react';
import { createPortal } from 'react-dom';

import { LABEL, SHEET, createLabelSheets, hatchPath, type ButtonLabel, type MeasureText } from '../domain/buttonLabels';
import { useStore } from '../state/store';
import { useModules } from './hooks';

// These fonts have the same character widths, so the labels look the same on every system
const LABEL_FONT = 'Arial, Helvetica, "Liberation Sans", sans-serif';
/** Makes the letters as narrow as on the original labels */
const LABEL_FONT_STRETCH = 0.76;

const RULER_LENGTH = 100;

function createMeasureText(): MeasureText {
  const context = document.createElement('canvas').getContext('2d');
  if (!context) return (text) => text.length * 0.7 * LABEL_FONT_STRETCH;
  const size = 100;
  context.font = `bold ${size}px ${LABEL_FONT}`;
  return (text) => (context.measureText(text).width / size) * LABEL_FONT_STRETCH;
}

function CutMark({ x }: { x: number }) {
  const { height, cutMarkOverhang: overhang, cutMarkTick: tick } = LABEL;
  return <path d={`M${x} ${-overhang}V${height + overhang}M${x - tick} 0H${x + tick}M${x - tick} ${height}H${x + tick}`} />;
}

function Label({ label, position }: { label: ButtonLabel; position: number }) {
  const width = LABEL.cells * LABEL.cellWidth;
  return (
    <>
      <text className="label-caption" y={-2.2}>{position}. Address {label.address}: {label.description}</text>
      {label.name && <text className="label-caption name" x={width + 5} y={-2.2}>({label.name})</text>}
      <g className="label-lines">
        {label.hatched.map((part) => <path key={part.x} d={hatchPath(part)} />)}
        <rect width={width} height={LABEL.height} />
        {Array.from({ length: LABEL.cells - 1 }, (_, i) => <path key={i} d={`M${(i + 1) * LABEL.cellWidth} 0V${LABEL.height}`} />)}
        {label.cutMarks.map((x) => <CutMark key={x} x={x} />)}
      </g>
      {label.lines.map((line, i) => (
        <text key={i} transform={`translate(${line.x} ${line.baseline}) scale(${LABEL_FONT_STRETCH} 1)`} fontFamily={LABEL_FONT} fontSize={line.fontSize} fontWeight="bold" textAnchor="middle">
          {line.text}
        </text>
      ))}
    </>
  );
}

function Sheet({ labels, index, count }: { labels: ButtonLabel[]; index: number; count: number }) {
  return (
    <svg className="label-sheet" width={`${SHEET.width}mm`} height={`${SHEET.height}mm`} viewBox={`0 0 ${SHEET.width} ${SHEET.height}`} role="img" aria-label={`Labels, page ${index + 1}`}>
      {labels.map((label, i) => (
        <g key={label.address} transform={`translate(${SHEET.left} ${SHEET.top + i * SHEET.pitch})`}>
          <Label label={label} position={index * SHEET.labelsPerSheet + i + 1} />
        </g>
      ))}
      <g transform={`translate(${SHEET.left} 287)`}>
        <path className="label-lines" d={`M0 0H${RULER_LENGTH}M0 -1V1M${RULER_LENGTH} -1V1`} />
        <text className="label-note" y="3.6">This line must be exactly {RULER_LENGTH} mm long. If not, print again at a scale of 100%.</text>
        <text className="label-note" x={LABEL.cells * LABEL.cellWidth} y="3.6" textAnchor="end">Page {index + 1} of {count}</text>
      </g>
    </svg>
  );
}

function Labels({ onClose }: { onClose: () => void }) {
  const modules = useModules();
  const allCaps = useStore((s) => s.labelsAllCaps);
  const setAllCaps = useStore((s) => s.setLabelsAllCaps);
  const measure = useMemo(createMeasureText, []);
  const sheets = useMemo(() => createLabelSheets(modules, measure, allCaps), [modules, measure, allCaps]);

  useEffect(() => {
    const onKeyDown = (event: KeyboardEvent) => event.key === 'Escape' && onClose();
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [onClose]);

  // Outside the app, so that printing can hide the app and lay out the sheets as normal pages
  return createPortal(
    <div className="labels-dialog" role="dialog" aria-label="Button labels">
      <header className="labels-header">
        <div>
          <h1>Button labels</h1>
          <p className="hint">
            Print on A4 at a scale of 100%, without "fit to page", and check the 100 mm line. Long names break at spaces, hyphens and slashes; buttons without a name stay empty.
          </p>
        </div>
        <label className="toggle">
          <input type="checkbox" checked={allCaps} onChange={(event) => setAllCaps(event.target.checked)} /> All caps
        </label>
        <button className="button primary" onClick={() => window.print()} disabled={sheets.length === 0}>
          <Printer size={15} /> Print
        </button>
        <button className="icon-button" onClick={onClose} title="Close">
          <X size={16} />
        </button>
      </header>
      <div className="labels-body">
        {sheets.map((labels, i) => <Sheet key={i} labels={labels} index={i} count={sheets.length} />)}
        {sheets.length === 0 && <p className="hint">There are no push button modules.</p>}
      </div>
    </div>,
    document.body,
  );
}

export function LabelsDialog() {
  const open = useStore((s) => s.labelsOpen);
  const setOpen = useStore((s) => s.setLabelsOpen);
  return open ? <Labels onClose={() => setOpen(false)} /> : null;
}
