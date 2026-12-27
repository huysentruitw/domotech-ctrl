import { irCodeNumber, type FilterConfig, type ModuleInfo, type PinDef } from '../api/model';

export function modulePinLabel(moduleType: string, pin: PinDef): string {
  if (pin.name) return pin.name;
  if (pin.valueType === 'TemperatureValue') return 'Temperature';

  const n = pin.index + 1;
  const input = pin.direction === 'I';

  const irCode = irCodeNumber(moduleType, pin);
  if (irCode !== undefined) return `IR code ${irCode}`;
  if (moduleType.startsWith('PushButton')) return input ? `LED ${n}` : `Button ${n}`;

  switch (moduleType) {
    case 'Input': return `Input ${n}`;
    case 'Dimmer': return input ? `Channel ${n}` : `Channel ${n} level`;
    case 'Relais': return input ? `Relay ${n}` : `Relay ${n} state`;
    case 'Teleruptor': return input ? `Teleruptor ${n}` : `Teleruptor ${n} state`;
    default: return `${input ? 'Input' : 'Output'} ${n}`;
  }
}

export function moduleTypeLabel(type: string): string {
  switch (type) {
    case 'PushButton': return 'Push buttons';
    case 'PushButtonWithIr': return 'Push buttons + IR';
    case 'PushButtonWithTemperature': return 'Push buttons + temp';
    case 'PushButtonWithLed': return 'Push buttons + LEDs';
    case 'Relais': return 'Relays';
    case 'Teleruptor': return 'Teleruptors';
    case 'Input': return 'Inputs';
    default: return type;
  }
}

export const moduleLabel = (module: ModuleInfo): string => module.name || moduleTypeLabel(module.type);

export function filterTypeLabel(type: string): string {
  switch (type) {
    case 'DigitalPassthrough': return 'Passthrough';
    case 'HeatingSource': return 'Heating source';
    case 'TemperatureSensor': return 'Temperature sensor';
    default: return type;
  }
}

/** Names are only unique per type, so this tells filters apart where nothing else shows the type */
export const filterLabel = ({ name, type }: Pick<FilterConfig, 'name' | 'type'>): string => `${name} (${filterTypeLabel(type)})`;

export function settingLabel(name: string): string {
  const words = name.replace(/([a-z])([A-Z])/g, '$1 $2').toLowerCase();
  return words.charAt(0).toUpperCase() + words.slice(1);
}

export function settingHint(name: string): string {
  switch (name) {
    case 'OnDuration': return 'Switches off this long after the last pulse on On. 0 leaves it on.';
    case 'OpenTime': return 'Time to open all the way. 0 when not known: the motor then gets power for 2 minutes.';
    case 'CloseTime': return 'Time to close all the way. With both times set, Home Assistant can also set a position.';
    case 'TemperatureOffset': return 'Added to what the sensor measures: use -1 when it reads 1 °C too high.';
    case 'OnLevel': return 'Brightness after a pulse on On. 0 uses the last level set by hand.';
    default: return '';
  }
}

/** What the schedule of this type of filter is about */
export const scheduleLabel = (type: string): string => (type === 'Climate' ? 'Schedule' : 'On input schedule');

export function scheduleHint(type: string): string {
  switch (type) {
    case 'Climate':
      return 'Used while the room is on Auto, which you choose in Home Assistant or with a button on the Auto pin. Heating starts at the time you set, so allow time to warm up.';
    case 'Light':
    case 'Dimmer':
      return 'When the On pin works, for example for a motion sensor that is only used at night. While disabled, the other pins and Home Assistant still work. Without any times, On always works.';
    default: return '';
  }
}

export function unitLabel(unit: string): string {
  switch (unit) {
    case 'Celsius': return '°C';
    case 'Percent': return '%';
    case 'Seconds': return 's';
    default: return unit;
  }
}

export function formatDuration(seconds: number): string {
  const minutes = Math.floor(seconds / 60);
  const rest = seconds % 60;
  return rest === 0 ? `${minutes} min` : `${minutes} min ${rest} s`;
}

/** The controller does not show these to Home Assistant */
export const isInHomeAssistant = (type: string): boolean => type !== 'Group' && type !== 'HeatingSource';

export function filterTypeHint(type: string): string {
  switch (type) {
    case 'Switch': return 'A switch in Home Assistant, toggled by a button';
    case 'Light': return 'An on/off light in Home Assistant, toggled by a button';
    case 'Dimmer': return 'A dimmable light in Home Assistant';
    case 'Shutter': return 'A cover in Home Assistant, with open, close and stop';
    case 'Climate': return 'A room thermostat with day and night presets and a weekly schedule, driving a valve';
    case 'HeatingSource': return 'Runs the boiler and circulation pump while any valve is open';
    case 'DigitalPassthrough': return 'Copies an input straight to an output';
    case 'TemperatureSensor': return 'A temperature sensor in Home Assistant, with history graphs';
    case 'Group': return 'Switches off all its lights with one button; wire Any on to the LED of that button';
    default: return '';
  }
}

export function valueTypeClass(valueType: string): string {
  switch (valueType) {
    case 'DigitalValue': return 'vt-digital';
    case 'DimmerControlValue': return 'vt-dimmer';
    case 'TemperatureValue': return 'vt-temperature';
    default: return 'vt-other';
  }
}

export function formatBytes(bytes: number | undefined): string {
  if (bytes === undefined || Number.isNaN(bytes)) return '–';
  return bytes >= 1024 ? `${(bytes / 1024).toFixed(0)} kB` : `${bytes} B`;
}
