export interface IrSignal {
  length: number;
  /** When the remote sends light; in between it pauses */
  pulses: Array<{ start: number; length: number }>;
}

/** A learned code has one hexadecimal digit for the length of each pulse and each pause, in turn and starting with a pulse */
export function parseIrSignal(code: string): IrSignal {
  const signal: IrSignal = { length: 0, pulses: [] };
  [...code].forEach((digit, i) => {
    const length = parseInt(digit, 16) || 0;
    if (i % 2 === 0) signal.pulses.push({ start: signal.length, length });
    signal.length += length;
  });
  return signal;
}
