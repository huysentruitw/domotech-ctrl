import { writeIni } from './ini';
import {
  filterToIni,
  moduleUpdateToIni,
  parseDetectedModules,
  parseDeviceInfo,
  parseFiltersFile,
  parseKnownFilters,
  parseLearnedOutput,
  parseModuleDescriptors,
  parseModuleScans,
  parseScanHistory,
  type DeviceInfo,
  type FilterConfig,
  type FilterDefinition,
  type FilterTypeDef,
  type ModuleInfo,
  type ModuleScans,
  type ModuleUpdate,
  type ScanMinute,
} from './model';
import { DeviceError, deviceCall, type DeviceRequest } from './transport';

export class DeviceClient {
  constructor(
    public readonly host: string,
    private readonly password = '',
  ) {}

  private call(path: string, request: DeviceRequest = {}): Promise<string> {
    return deviceCall(this.host, path, { ...request, password: this.password });
  }

  async getInfo(): Promise<DeviceInfo> {
    return parseDeviceInfo(await this.call('/', { timeoutMs: 6_000 }));
  }

  async getKnownFilters(): Promise<FilterTypeDef[]> {
    return parseKnownFilters(await this.call('/known-filters'));
  }

  async getModules(): Promise<ModuleInfo[]> {
    return parseModuleDescriptors(await this.call('/configuration/modules'));
  }

  async getFilters(): Promise<FilterConfig[]> {
    return parseFiltersFile(await this.getFile('Filter.ini'));
  }

  async detectModules(): Promise<number> {
    const text = await this.call('/configuration/detect-modules', { method: 'POST', timeoutMs: 60_000 });
    return parseDetectedModules(text) ?? 0;
  }

  async updateModule(address: number, update: ModuleUpdate): Promise<void> {
    await this.call(`/configuration/update-module?address=${address}`, { method: 'POST', body: writeIni([moduleUpdateToIni(update)]) });
  }

  /** Also removes every filter connected to the module */
  async forgetModule(address: number): Promise<void> {
    await this.call(`/configuration/forget-module?address=${address}`, { method: 'POST' });
  }

  /** To call every second or so, until it returns the output of the learned IR code. With an output, it replaces the code of that output */
  async learnIrCode(address: number, output?: number): Promise<number | null> {
    const query = `address=${address}${output === undefined ? '' : `&output=${output}`}`;
    return parseLearnedOutput(await this.call(`/configuration/learn-ir-code?${query}`, { method: 'POST' }));
  }

  async forgetIrCode(address: number, output: number): Promise<void> {
    await this.call(`/configuration/forget-ir-code?address=${address}&output=${output}`, { method: 'POST' });
  }

  async forgetEverything(): Promise<void> {
    await this.call('/configuration/forget-everything', { method: 'POST' });
  }

  async createFilter(filter: FilterDefinition): Promise<string> {
    const id = (await this.call('/configuration/filter', { method: 'POST', body: writeIni([filterToIni(filter)]) })).trim();
    if (!id) throw new DeviceError('The controller did not return the id of the new filter');
    return id;
  }

  async updateFilter(id: string, filter: FilterDefinition): Promise<void> {
    await this.call(`/configuration/update-filter?id=${encodeURIComponent(id)}`, {
      method: 'POST',
      body: writeIni([filterToIni(filter)]),
    });
  }

  async removeFilter(id: string): Promise<void> {
    await this.call(`/configuration/remove-filter?id=${encodeURIComponent(id)}`, { method: 'POST' });
  }

  async getDiagnostics(): Promise<string> {
    return this.call('/diagnostics');
  }

  /** Null when the firmware does not have it yet */
  async getScanHistory(): Promise<ScanMinute[] | null> {
    const text = await this.callIfKnown('/diagnostics/scanning');
    return text === null ? null : parseScanHistory(text, Date.now());
  }

  /** Null when the firmware does not have it yet */
  async getModuleScans(): Promise<ModuleScans[] | null> {
    const text = await this.callIfKnown('/diagnostics/scanning/modules');
    return text === null ? null : parseModuleScans(text);
  }

  private async callIfKnown(path: string): Promise<string | null> {
    try {
      return await this.call(path);
    } catch (error) {
      if (error instanceof DeviceError && error.status === 404) return null;
      throw error;
    }
  }

  async listFiles(): Promise<string[]> {
    const text = await this.call('/files');
    return text.split(/\r?\n/).map((line) => line.trim()).filter(Boolean);
  }

  async getFile(name: string): Promise<string> {
    return this.call(`/files/${encodeURIComponent(name)}`);
  }

  async factoryReset(): Promise<string> {
    return this.call('/reset', { method: 'POST' });
  }

  async setPassword(newPassword: string): Promise<void> {
    await this.call('/password', { method: 'POST', body: newPassword });
  }

  async updateFirmware(image: Uint8Array<ArrayBuffer>): Promise<void> {
    await this.call('/firmware', { method: 'POST', body: image, timeoutMs: 180_000 });
  }
}
