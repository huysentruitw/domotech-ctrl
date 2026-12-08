export interface IniSection {
  name: string;
  entries: Array<[key: string, value: string]>;
}

export function parseIni(text: string): IniSection[] {
  const sections: IniSection[] = [];
  let current: IniSection | null = null;

  for (const rawLine of text.split(/\r?\n/)) {
    const line = rawLine.trim();
    if (line === '' || line.startsWith(';') || line.startsWith('#')) continue;

    if (line.startsWith('[') && line.endsWith(']')) {
      current = { name: line.slice(1, -1).trim(), entries: [] };
      sections.push(current);
      continue;
    }

    const separator = line.indexOf('=');
    if (separator < 0 || current === null) continue;

    current.entries.push([line.slice(0, separator).trim(), line.slice(separator + 1).trim()]);
  }

  return sections;
}

export function getValue(section: IniSection, key: string): string | undefined {
  return section.entries.find(([k]) => k === key)?.[1];
}

export function writeIni(sections: IniSection[]): string {
  return sections
    .map((section) => [`[${section.name}]`, ...section.entries.map(([key, value]) => `${key}=${value}`)].join('\n') + '\n')
    .join('\n');
}
