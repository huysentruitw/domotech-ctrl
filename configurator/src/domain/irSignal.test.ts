import { describe, expect, it } from 'vitest';

import { parseIrSignal } from './irSignal';

describe('parseIrSignal', () => {
  it('takes pulses and pauses in turn', () => {
    expect(parseIrSignal('F8131')).toEqual({
      length: 28,
      pulses: [{ start: 0, length: 15 }, { start: 23, length: 1 }, { start: 27, length: 1 }],
    });
  });

  it('has nothing to show for a code that is empty', () => {
    expect(parseIrSignal('')).toEqual({ length: 0, pulses: [] });
  });
});
