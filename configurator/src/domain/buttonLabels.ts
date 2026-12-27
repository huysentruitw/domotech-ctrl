import type { ModuleInfo } from '../api/model';

/**
 * The paper labels behind the buttons of a push button module. All sizes are in millimeters and must match the frame of the
 * module: they were measured on a print-out of the original configuration software, so do not round or restyle them.
 */
export const LABEL = {
  cells: 8,
  cellWidth: 18,
  height: 11.4,
  /** How far cut marks stick out above and below the label, and to both sides on its edges */
  cutMarkOverhang: 1.3,
  cutMarkTick: 1,
} as const;

export const SHEET = {
  width: 210,
  /** Slightly less than A4: a sheet as high as the paper can push an empty page out of the printer */
  height: 296,
  left: 15,
  /** Top of the first label */
  top: 9.3,
  /** From the top of one label to the top of the next */
  pitch: 20,
  labelsPerSheet: 14,
} as const;

/** The buttons are not in the middle of the cells: the frame hides the right side */
const TEXT_CENTER = 7.5;
const TEXT_CENTER_AT_RIGHT_EDGE = 7.2;
/** Next to a display, the first button sits further to the right, and the frame hides the left side */
const DISPLAY_INSET = 2.8;
const TEXT_CENTER_Y = 5.75;

/** The widest text on the original labels */
export const MAX_TEXT_WIDTH = 13;
export const FONT_SIZE = 2.9;
const LINE_HEIGHT = 3.3;
const MAX_LINES = 3;
const HATCH_DISTANCE = 2.4;
/** Height of a capital, for the font size 1 */
const CAP_HEIGHT = 0.716;

/** Measures the width of a text for the font size 1 */
export type MeasureText = (text: string) => number;

export interface FittedText {
  lines: string[];
  fontSize: number;
}

export interface TextLine {
  text: string;
  /** The middle of the text */
  x: number;
  baseline: number;
  fontSize: number;
}

export interface ButtonLabel {
  address: number;
  /** What the module is, "8 push buttons" */
  description: string;
  name: string;
  lines: TextLine[];
  /** Parts without a button, to cut away or that stay hidden */
  hatched: Array<{ x: number; width: number }>;
  cutMarks: number[];
}

interface Shape {
  /** The cell of each button, in the order of the outputs. Cells 0-3 are the top row, 4-7 the bottom row */
  buttonCells: number[];
  hasDisplay: boolean;
  extra: string;
}

const DISPLAY_BUTTON_CELLS = [0, 3, 4, 5, 6, 7];

const SHAPES: Record<string, Shape> = {
  PushButton: { buttonCells: [0, 1, 2, 3, 4, 5, 6, 7], hasDisplay: false, extra: '' },
  PushButtonWithLed: { buttonCells: [4, 5, 6, 7], hasDisplay: false, extra: ' + indicator LEDs' },
  PushButtonWithTemperature: { buttonCells: DISPLAY_BUTTON_CELLS, hasDisplay: true, extra: ' + temp. sensor' },
  PushButtonWithIr: { buttonCells: DISPLAY_BUTTON_CELLS, hasDisplay: true, extra: ' + IR sensor' },
};

export const hasButtonLabel = (module: ModuleInfo): boolean => module.type in SHAPES;

/** All ways to divide the parts over at most maxLines lines */
function divide(parts: string[], maxLines: number): string[][] {
  if (parts.length === 0) return [[]];
  if (maxLines === 0) return [];
  return parts.flatMap((_, i) => divide(parts.slice(i + 1), maxLines - 1).map((rest) => [parts.slice(0, i + 1).join('').trim(), ...rest]));
}

/** Breaks after spaces, hyphens and slashes where that keeps the text largest, and shrinks what still does not fit */
export function fitText(text: string, measure: MeasureText): FittedText {
  const parts = text.trim().match(/[^\s/-]*(?:[/-]+|\s+|$)/g)?.filter((part) => part !== '') ?? [];
  if (parts.length === 0) return { lines: [], fontSize: FONT_SIZE };

  const candidates = divide(parts, MAX_LINES).map((lines) => {
    const width = Math.max(...lines.map(measure));
    return { lines, width, fontSize: Math.min(FONT_SIZE, MAX_TEXT_WIDTH / width) };
  });
  const [best] = candidates.sort((a, b) => b.fontSize - a.fontSize || a.lines.length - b.lines.length || a.width - b.width);
  return { lines: best.lines, fontSize: best.fontSize };
}

function textCenter(cell: number, hasDisplay: boolean): number {
  const isAtRightEdge = cell % 4 === 3;
  const inset = hasDisplay && cell === 0 ? DISPLAY_INSET : 0;
  return cell * LABEL.cellWidth + inset + (isAtRightEdge ? TEXT_CENTER_AT_RIGHT_EDGE : TEXT_CENTER);
}

function placeText(text: string, x: number, measure: MeasureText): TextLine[] {
  const { lines, fontSize } = fitText(text, measure);
  const firstBaseline = TEXT_CENTER_Y + (CAP_HEIGHT * fontSize) / 2 - ((lines.length - 1) * LINE_HEIGHT) / 2;
  return lines.map((line, i) => ({ text: line, x, baseline: firstBaseline + i * LINE_HEIGHT, fontSize }));
}

function hatchedParts(usedCells: Set<number>, hasDisplay: boolean): ButtonLabel['hatched'] {
  const parts: ButtonLabel['hatched'] = [];
  if (hasDisplay && usedCells.has(0)) parts.push({ x: 0, width: DISPLAY_INSET });
  for (let cell = 0; cell < LABEL.cells; cell++) {
    if (usedCells.has(cell)) continue;
    const start = cell;
    while (cell + 1 < LABEL.cells && !usedCells.has(cell + 1)) cell++;
    parts.push({ x: start * LABEL.cellWidth, width: (cell + 1 - start) * LABEL.cellWidth });
  }
  return parts;
}

function createLabel(module: ModuleInfo, measure: MeasureText, allCaps: boolean): ButtonLabel {
  const { buttonCells, hasDisplay, extra } = SHAPES[module.type];
  const buttons = module.outputs
    .filter((pin) => pin.valueType === 'DigitalValue' && buttonCells[pin.index] !== undefined)
    .map((pin) => ({ name: allCaps ? pin.name.toUpperCase() : pin.name, cell: buttonCells[pin.index] }));

  return {
    address: module.address,
    description: `${buttons.length} push buttons${extra}`,
    name: module.name,
    lines: buttons.flatMap(({ name, cell }) => placeText(name, textCenter(cell, hasDisplay), measure)),
    hatched: hatchedParts(new Set(buttons.map((button) => button.cell)), hasDisplay),
    // Between the top and the bottom row, and around the display
    cutMarks: (hasDisplay ? [1, 3, 4] : [4]).map((cell) => cell * LABEL.cellWidth),
  };
}

/** Diagonal lines as an SVG path. Not an SVG pattern: browsers print that as a coarse image */
export function hatchPath({ x, width }: { x: number; width: number }): string {
  const { height } = LABEL;
  const lines: string[] = [];
  for (let start = HATCH_DISTANCE - height; start < width; start += HATCH_DISTANCE) {
    const from = Math.max(start, 0);
    const to = Math.min(start + height, width);
    lines.push(`M${(x + from).toFixed(2)} ${(from - start).toFixed(2)}L${(x + to).toFixed(2)} ${(to - start).toFixed(2)}`);
  }
  return lines.join('');
}

/** The labels of all push button modules, divided over sheets of paper. All caps only applies to the text for the buttons */
export function createLabelSheets(modules: ModuleInfo[], measure: MeasureText, allCaps = false): ButtonLabel[][] {
  const labels = modules.filter(hasButtonLabel).map((module) => createLabel(module, measure, allCaps));
  const sheets: ButtonLabel[][] = [];
  for (let i = 0; i < labels.length; i += SHEET.labelsPerSheet) sheets.push(labels.slice(i, i + SHEET.labelsPerSheet));
  return sheets;
}
