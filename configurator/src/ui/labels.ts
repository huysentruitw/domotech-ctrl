import type { PinDef } from '../api/model';

export function modulePinLabel(moduleType: string, pin: PinDef): string {
  if (pin.name) return pin.name;
  if (pin.valueType === 'TemperatureValue') return 'Temperature';

  const n = pin.index + 1;
  const input = pin.direction === 'I';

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

export function filterTypeLabel(type: string): string {
  return type === 'DigitalPassthrough' ? 'Passthrough' : type;
}

export function filterTypeHint(type: string): string {
  switch (type) {
    case 'Switch': return 'A switch in Home Assistant, toggled by a button';
    case 'Light': return 'An on/off light in Home Assistant, toggled by a button';
    case 'Dimmer': return 'A dimmable light in Home Assistant';
    case 'Shutter': return 'A cover in Home Assistant, with open, close and stop';
    case 'Climate': return 'Thermostat (not wireable yet: no pins)';
    case 'DigitalPassthrough': return 'Copies an input straight to an output';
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
