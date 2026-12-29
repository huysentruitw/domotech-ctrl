import { describe, expect, it } from 'vitest';

import { errorsPer100Scans, formatErrorRate, modulesWithErrors } from './moduleErrors';

describe('the modules with errors', () => {
  it('have the worst first, for how often they are polled', () => {
    const oftenPolled = { address: 3, scans: 2000, retries: 10, failures: 0 };
    const good = { address: 4, scans: 1000, retries: 0, failures: 0 };
    const worst = { address: 5, scans: 1000, retries: 6, failures: 2 };
    expect(modulesWithErrors([oftenPolled, good, worst])).toEqual([worst, oftenPolled]);
  });

  it('are in the order of their address when they are as bad', () => {
    const counts = { scans: 100, retries: 1, failures: 0 };
    expect(modulesWithErrors([{ address: 9, ...counts }, { address: 2, ...counts }]).map((m) => m.address)).toEqual([2, 9]);
  });
});

describe('the error rate', () => {
  it('counts retries and failures', () => {
    expect(errorsPer100Scans({ scans: 200, retries: 2, failures: 1 })).toBe(1.5);
    expect(errorsPer100Scans({ scans: 0, retries: 0, failures: 0 })).toBe(0);
  });

  it('does not show a few errors as none', () => {
    expect(formatErrorRate(0)).toBe('0.0');
    expect(formatErrorRate(0.004)).toBe('< 0.1');
    expect(formatErrorRate(13.04)).toBe('13.0');
  });
});
