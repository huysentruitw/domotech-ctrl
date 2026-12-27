import { describe, expect, it } from 'vitest';

import type { ModuleInfo, PinDef } from '../api/model';
import { FONT_SIZE, LABEL, MAX_TEXT_WIDTH, SHEET, createLabelSheets, fitText, hatchPath, type ButtonLabel, type MeasureText } from './buttonLabels';

/** Every character is half as wide as the font size: 8 characters fit on a line */
const measure: MeasureText = (text) => text.length * 0.5;

const outputs = (names: string[], valueType = 'DigitalValue', first = 0): PinDef[] =>
  names.map((name, i) => ({ direction: 'O', index: first + i, name, valueType }));

const module = (type: string, address: number, pins: PinDef[], name = ''): ModuleInfo => ({ id: `A${address}`, type, address, name, inputs: [], outputs: pins });

const labelOf = (m: ModuleInfo): ButtonLabel => createLabelSheets([m], measure)[0][0];
const textAt = (label: ButtonLabel) => label.lines.map((line) => [line.text, Number(line.x.toFixed(2))]);

const EIGHT = ['A', 'B', 'C', 'D', 'E', 'F', 'G', 'H'];

describe('createLabelSheets', () => {
  it('puts 8 buttons in 8 cells, with the text where the frame shows it', () => {
    const label = labelOf(module('PushButton', 12, outputs(EIGHT), 'Hall'));

    expect(label).toMatchObject({ address: 12, name: 'Hall', description: '8 push buttons', hatched: [], cutMarks: [72] });
    expect(textAt(label)).toEqual([['A', 7.5], ['B', 25.5], ['C', 43.5], ['D', 61.2], ['E', 79.5], ['F', 97.5], ['G', 115.5], ['H', 133.2]]);
  });

  it('puts the buttons of a module with LEDs in the bottom row', () => {
    const label = labelOf(module('PushButtonWithLed', 11, outputs(['A', 'B', 'C', 'D'])));

    expect(label.description).toBe('4 push buttons + indicator LEDs');
    expect(textAt(label)).toEqual([['A', 79.5], ['B', 97.5], ['C', 115.5], ['D', 133.2]]);
    expect(label.hatched).toEqual([{ x: 0, width: 72 }]);
    expect(label.cutMarks).toEqual([72]);
  });

  it('leaves out the display of a module with a temperature sensor', () => {
    const pins = [...outputs(['A', 'B', 'C', 'D', 'E', 'F']), ...outputs(['Room'], 'TemperatureValue', 6)];
    const label = labelOf(module('PushButtonWithTemperature', 16, pins));

    expect(label.description).toBe('6 push buttons + temp. sensor');
    expect(textAt(label)).toEqual([['A', 10.3], ['B', 61.2], ['C', 79.5], ['D', 97.5], ['E', 115.5], ['F', 133.2]]);
    expect(label.hatched).toEqual([{ x: 0, width: 2.8 }, { x: 18, width: 36 }]);
    expect(label.cutMarks).toEqual([18, 54, 72]);
  });

  it('leaves out the keys of a remote control', () => {
    const label = labelOf(module('PushButtonWithIr', 17, outputs(['A', 'B', 'C', 'D', 'E', 'F', 'Remote'])));

    expect(label.description).toBe('6 push buttons + IR sensor');
    expect(label.lines.map((line) => line.text)).toEqual(['A', 'B', 'C', 'D', 'E', 'F']);
  });

  it('leaves the label of a button without a name empty, but does not hatch it', () => {
    const label = labelOf(module('PushButton', 12, outputs(['A', '', 'C', 'D', 'E', 'F', 'G', 'H'])));

    expect(label.lines).toHaveLength(7);
    expect(label.hatched).toEqual([]);
  });

  it('hatches buttons that the module does not have', () => {
    expect(labelOf(module('PushButton', 12, outputs(['A', 'B', 'C', 'D', 'E', 'F']))).hatched).toEqual([{ x: 108, width: 36 }]);
  });

  it('fits the text in capitals, but keeps the name of the module', () => {
    const wideCapitals: MeasureText = (text) => measure(text) * (text === text.toUpperCase() ? 1.5 : 1);
    const hall = module('PushButton', 12, outputs(['Café on']), 'Hall');

    const [[asNamed]] = createLabelSheets([hall], wideCapitals);
    const [[inCapitals]] = createLabelSheets([hall], wideCapitals, true);

    expect(asNamed.lines.map((line) => line.text)).toEqual(['Café on']);
    expect(inCapitals.lines.map((line) => line.text)).toEqual(['CAFÉ', 'ON']);
    expect(inCapitals.name).toBe('Hall');
  });

  it('centers the lines around the same height', () => {
    const middle = (name: string) => {
      const baselines = labelOf(module('PushButton', 12, outputs([name]))).lines.map((line) => line.baseline);
      return (Math.min(...baselines) + Math.max(...baselines)) / 2;
    };

    expect(middle('One two three')).toBeCloseTo(middle('One'));
    expect(middle('Kitchens cupboards worktops')).toBeCloseTo(middle('One'));
  });

  it('skips modules without buttons and starts a new sheet when one is full', () => {
    const buttons = Array.from({ length: SHEET.labelsPerSheet + 2 }, (_, i) => module('PushButton', i + 1, outputs(EIGHT)));
    const sheets = createLabelSheets([module('Relais', 100, outputs(['X'])), ...buttons], measure);

    expect(sheets.map((sheet) => sheet.length)).toEqual([SHEET.labelsPerSheet, 2]);
    expect(sheets[1][0].address).toBe(SHEET.labelsPerSheet + 1);
  });

  it('has no sheets without push button modules', () => {
    expect(createLabelSheets([module('Relais', 1, outputs(['X']))], measure)).toEqual([]);
  });
});

describe('hatchPath', () => {
  it('stays within the part, however narrow', () => {
    for (const part of [{ x: 0, width: 2.8 }, { x: 18, width: 36 }]) {
      const points = [...hatchPath(part).matchAll(/[ML]([\d.-]+) ([\d.-]+)/g)].map(([, x, y]) => [Number(x), Number(y)]);

      expect(points.length).toBeGreaterThan(0);
      for (const [x, y] of points) {
        expect(x).toBeGreaterThanOrEqual(part.x);
        expect(x).toBeLessThanOrEqual(part.x + part.width);
        expect(y).toBeGreaterThanOrEqual(0);
        expect(y).toBeLessThanOrEqual(LABEL.height);
      }
    }
  });
});

describe('fitText', () => {
  it('keeps a text that fits on one line', () => {
    expect(fitText('All off', measure)).toEqual({ lines: ['All off'], fontSize: FONT_SIZE });
  });

  it('breaks at spaces, over as few lines as possible', () => {
    expect(fitText('Dining wall', measure).lines).toEqual(['Dining', 'wall']);
    expect(fitText('Shutters office half', measure).lines).toEqual(['Shutters', 'office', 'half']);
  });

  it('breaks after a hyphen or a slash and keeps it', () => {
    expect(fitText('Coffee-table', measure).lines).toEqual(['Coffee-', 'table']);
    expect(fitText('Living on/off', measure).lines).toEqual(['Living', 'on/off']);
    expect(fitText('Upstairs/hall', measure).lines).toEqual(['Upstairs/', 'hall']);
  });

  it('shrinks a text with a word that is too long', () => {
    const { lines, fontSize } = fitText('Conservatories lamp', measure);

    expect(lines).toEqual(['Conservatories', 'lamp']);
    expect(measure('Conservatories') * fontSize).toBeCloseTo(MAX_TEXT_WIDTH);
  });

  it('never breaks into more than three lines', () => {
    const { lines, fontSize } = fitText('One two three four five six seven', measure);

    expect(lines).toHaveLength(3);
    expect(lines.join(' ')).toBe('One two three four five six seven');
    expect(Math.max(...lines.map(measure)) * fontSize).toBeLessThanOrEqual(MAX_TEXT_WIDTH + 1e-9);
  });

  it('has no lines for an empty text', () => {
    expect(fitText('', measure).lines).toEqual([]);
  });
});
