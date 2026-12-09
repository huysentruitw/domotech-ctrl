import type { XY } from '../domain/layout';

const PREFIX = 'domotech-configurator.';

export function loadSetting(name: string, fallback: string): string {
  try {
    return localStorage.getItem(PREFIX + name) ?? fallback;
  } catch {
    return fallback;
  }
}

export function saveSetting(name: string, value: string): void {
  try {
    localStorage.setItem(PREFIX + name, value);
  } catch {
    // Not persisted; fine
  }
}

export function loadPassword(host: string): string {
  return loadSetting(`password.${host}`, '');
}

export function savePassword(host: string, password: string): void {
  saveSetting(`password.${host}`, password);
}

export function loadLayout(host: string): Record<string, XY> {
  try {
    const parsed = JSON.parse(localStorage.getItem(`${PREFIX}layout.${host}`) ?? '{}');
    return parsed && typeof parsed === 'object' ? parsed : {};
  } catch {
    return {};
  }
}

export function saveLayout(host: string, layout: Record<string, XY>): void {
  try {
    // Merged, so positions of temporarily removed filters survive
    localStorage.setItem(`${PREFIX}layout.${host}`, JSON.stringify({ ...loadLayout(host), ...layout }));
  } catch {
    // Not persisted; fine
  }
}
