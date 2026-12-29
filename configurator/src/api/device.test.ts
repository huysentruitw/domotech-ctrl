import { beforeEach, describe, expect, it, vi } from 'vitest';

import { createMockController } from '../../mock/controller.mjs';
import { DeviceClient } from './device';
import { deviceCall, DeviceError } from './transport';

vi.mock('./transport', async (importOriginal) => ({ ...(await importOriginal<typeof import('./transport')>()), deviceCall: vi.fn() }));

describe('the scan history', () => {
  const client = new DeviceClient('controller');

  beforeEach(() => {
    vi.mocked(deviceCall).mockReset();
  });

  it('has a full day from the mock controller', async () => {
    vi.mocked(deviceCall).mockImplementation(async (_host, path) => createMockController().handle('GET', path)[1]);
    const minutes = await client.getScanHistory();
    expect(minutes).toHaveLength(24 * 60);
    expect(minutes!.some((minute) => minute.failures > 0)).toBe(true);
    expect(Math.abs(Date.now() - minutes!.at(-1)!.endedAt)).toBeLessThan(61_000);
  });

  it('is null when the firmware does not have it yet', async () => {
    vi.mocked(deviceCall).mockRejectedValue(new DeviceError('Nothing matches the given URI', 404));
    await expect(client.getScanHistory()).resolves.toBeNull();
  });

  it('passes on other errors', async () => {
    vi.mocked(deviceCall).mockRejectedValue(new DeviceError('Missing or wrong password', 401));
    await expect(client.getScanHistory()).rejects.toThrow('Missing or wrong password');
  });
});

describe('the scans per module', () => {
  const client = new DeviceClient('controller');

  beforeEach(() => {
    vi.mocked(deviceCall).mockReset();
  });

  it('has the modules of the mock controller', async () => {
    const controller = createMockController();
    vi.mocked(deviceCall).mockImplementation(async (_host, path) => controller.handle('GET', path)[1]);
    const scans = await client.getModuleScans();
    expect(scans!.map((module) => module.address)).toEqual(controller.modules.map((module) => module.address));
  });

  it('is null when the firmware does not have it yet', async () => {
    vi.mocked(deviceCall).mockRejectedValue(new DeviceError('Nothing matches the given URI', 404));
    await expect(client.getModuleScans()).resolves.toBeNull();
  });
});
