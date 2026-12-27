import { writeIni } from './ini';
import {
  filterToIni,
  hasIrCodeOutputs,
  moduleUpdateToIni,
  parseDetectedModules,
  parseDeviceInfo,
  parseFiltersFile,
  parseKnownFilters,
  parseIrCodesFile,
  parseLearnedIrCode,
  parseModuleDescriptors,
  withIrCodes,
  type DeviceInfo,
  type FilterConfig,
  type FilterDefinition,
  type FilterTypeDef,
  type ModuleInfo,
  type ModuleUpdate,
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
    const modules = parseModuleDescriptors(await this.call('/configuration/modules'));
    return modules.some(hasIrCodeOutputs) ? withIrCodes(modules, parseIrCodesFile(await this.getFile('IrCodes.ini'))) : modules;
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

  /** To call every second or so, until it returns the number of the learned code. With a number, it replaces that code */
  async learnIrCode(address: number, number?: number): Promise<number | null> {
    const query = `address=${address}${number === undefined ? '' : `&number=${number}`}`;
    return parseLearnedIrCode(await this.call(`/configuration/learn-ir-code?${query}`, { method: 'POST' }));
  }

  async renameIrCode(number: number, name: string): Promise<void> {
    await this.call(`/configuration/rename-ir-code?number=${number}`, { method: 'POST', body: writeIni([{ name: 'IrCode', entries: [['Name', name]] }]) });
  }

  async forgetIrCode(number: number): Promise<void> {
    await this.call(`/configuration/forget-ir-code?number=${number}`, { method: 'POST' });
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
