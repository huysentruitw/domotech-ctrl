import { writeIni } from './ini';
import {
  filterToIni,
  parseCreatedFilters,
  parseDetectedModules,
  parseDeviceInfo,
  parseFiltersFile,
  parseKnownFilters,
  parseModuleDescriptors,
  pinNamesToIni,
  type DeviceInfo,
  type PinRef,
  type FilterConfig,
  type FilterTypeDef,
  type ModuleInfo,
} from './model';
import { DeviceError, deviceCall } from './transport';

export class DeviceClient {
  constructor(public readonly host: string) {}

  async getInfo(): Promise<DeviceInfo> {
    return parseDeviceInfo(await deviceCall(this.host, '/', { timeoutMs: 6_000 }));
  }

  async getKnownFilters(): Promise<FilterTypeDef[]> {
    return parseKnownFilters(await deviceCall(this.host, '/known-filters'));
  }

  async getModules(): Promise<ModuleInfo[]> {
    return parseModuleDescriptors(await deviceCall(this.host, '/configuration/modules'));
  }

  async getFilters(): Promise<FilterConfig[]> {
    return parseFiltersFile(await this.getFile('Filter.ini'));
  }

  async detectModules(): Promise<number> {
    const text = await deviceCall(this.host, '/configuration/detect-modules', { method: 'POST', timeoutMs: 60_000 });
    return parseDetectedModules(text) ?? 0;
  }

  async updateModulePinNames(address: number, names: Array<{ pin: PinRef; name: string }>): Promise<void> {
    await deviceCall(this.host, `/configuration/update-module?address=${address}`, { method: 'POST', body: writeIni([pinNamesToIni(names)]) });
  }

  /** Also removes every filter connected to the module */
  async forgetModule(address: number): Promise<void> {
    await deviceCall(this.host, `/configuration/forget-module?address=${address}`, { method: 'POST' });
  }

  async forgetEverything(): Promise<void> {
    await deviceCall(this.host, '/configuration/forget-everything', { method: 'POST' });
  }

  async createFilter(filter: FilterConfig): Promise<void> {
    const text = await deviceCall(this.host, '/configuration/filter', { method: 'POST', body: writeIni([filterToIni(filter)]) });
    if (parseCreatedFilters(text) !== 1) {
      // The endpoint only reports a count, not why
      throw new DeviceError('The controller refused the filter (id taken, or a pin is already in use)');
    }
  }

  async updateFilter(currentId: string, filter: FilterConfig): Promise<void> {
    await deviceCall(this.host, `/configuration/update-filter?id=${encodeURIComponent(currentId)}`, {
      method: 'POST',
      body: writeIni([filterToIni(filter)]),
    });
  }

  async removeFilter(id: string): Promise<void> {
    await deviceCall(this.host, `/configuration/remove-filter?id=${encodeURIComponent(id)}`, { method: 'POST' });
  }

  async getDiagnostics(): Promise<string> {
    return deviceCall(this.host, '/diagnostics');
  }

  async listFiles(): Promise<string[]> {
    const text = await deviceCall(this.host, '/files');
    return text.split(/\r?\n/).map((line) => line.trim()).filter(Boolean);
  }

  async getFile(name: string): Promise<string> {
    return deviceCall(this.host, `/files/${encodeURIComponent(name)}`);
  }

  async factoryReset(): Promise<string> {
    return deviceCall(this.host, '/reset', { method: 'POST' });
  }
}
