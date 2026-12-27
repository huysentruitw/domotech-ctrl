import { useEffect, useState, type KeyboardEvent } from 'react';

import { irCodeNumber, type ModuleInfo, type PinDef } from '../api/model';
import { MAX_PIN_NAME_LENGTH, moduleNameKey, pinNameKey, validatePinName } from '../domain/draft';
import { useStore } from '../state/store';
import { useNameEdited } from './hooks';
import { modulePinLabel, moduleTypeLabel } from './labels';

interface NameProps {
  name: string;
  /** Shown while there is no name */
  defaultLabel: string;
  edited: boolean;
  /** Returns whether the name was accepted */
  rename: (name: string) => boolean;
}

function useNameEditing({ name, rename }: NameProps, onDone?: () => void) {
  const [value, setValue] = useState(name);
  useEffect(() => setValue(name), [name]);

  const commit = () => {
    const trimmed = value.trim();
    if (trimmed === name || rename(trimmed)) onDone?.();
  };

  const onKeyDown = (event: KeyboardEvent<HTMLInputElement>) => {
    if (event.key === 'Enter') commit();
    if (event.key === 'Escape') {
      setValue(name);
      onDone?.();
    }
  };

  return { value, setValue, commit, onKeyDown };
}

function EditableName(props: NameProps & { className: string; what: string }) {
  const { name, defaultLabel, edited, className, what } = props;
  const [editing, setEditing] = useState(false);
  const { value, setValue, commit, onKeyDown } = useNameEditing(props, () => setEditing(false));

  if (editing) {
    return (
      <input
        className="pin-name-input nodrag nopan"
        autoFocus
        value={value}
        maxLength={MAX_PIN_NAME_LENGTH}
        placeholder={defaultLabel}
        onChange={(event) => setValue(event.target.value)}
        onBlur={commit}
        onKeyDown={onKeyDown}
        spellCheck={false}
      />
    );
  }

  return (
    <span
      className={`${className}${name ? '' : ' unnamed'}${edited ? ' edited' : ''}`}
      onDoubleClick={(event) => {
        event.stopPropagation();
        setEditing(true);
      }}
      title={edited ? 'Renamed, not applied yet. Double-click to change' : `Double-click to name this ${what}`}
    >
      {name || defaultLabel}
    </span>
  );
}

function NameField(props: NameProps & { className?: string }) {
  const { defaultLabel, edited, className = '' } = props;
  const { value, setValue, commit, onKeyDown } = useNameEditing(props);

  return (
    <input
      className={`${className}${edited ? ' edited' : ''}`}
      value={value}
      maxLength={MAX_PIN_NAME_LENGTH}
      placeholder={defaultLabel}
      onChange={(event) => setValue(event.target.value)}
      onBlur={commit}
      onKeyDown={(event) => {
        if (event.key === 'Enter') (event.target as HTMLInputElement).blur(); // Which commits
        else onKeyDown(event);
      }}
      spellCheck={false}
      aria-label={`Name of ${defaultLabel}`}
    />
  );
}

interface PinProps {
  address: number;
  moduleType: string;
  pin: PinDef;
}

function usePinName({ address, moduleType, pin }: PinProps): NameProps {
  const renameModulePin = useStore((s) => s.renameModulePin);
  const renameIrCode = useStore((s) => s.renameIrCode);
  const irCode = irCodeNumber(moduleType, pin);
  return {
    name: pin.name,
    defaultLabel: modulePinLabel(moduleType, { ...pin, name: '' }),
    edited: useNameEdited(pinNameKey(address, pin)),
    rename: (name) => {
      if (irCode === undefined) return renameModulePin(address, pin, name);
      if (validatePinName(name) !== null) return false;
      void renameIrCode(irCode, name);
      return true;
    },
  };
}

function useModuleName(module: ModuleInfo): NameProps {
  const renameModule = useStore((s) => s.renameModule);
  return {
    name: module.name,
    defaultLabel: moduleTypeLabel(module.type),
    edited: useNameEdited(moduleNameKey(module.address)),
    rename: (name) => renameModule(module.address, name),
  };
}

export function EditablePinName(props: PinProps) {
  return <EditableName {...usePinName(props)} className="pin-label" what="pin" />;
}

export function PinNameField(props: PinProps) {
  return <NameField {...usePinName(props)} className="pin-name-field" />;
}

export function EditableModuleName({ module }: { module: ModuleInfo }) {
  return <EditableName {...useModuleName(module)} className="node-title" what="module" />;
}

export function ModuleNameField({ module }: { module: ModuleInfo }) {
  return (
    <label className="field">
      <span className="field-label">Name</span>
      <NameField {...useModuleName(module)} />
    </label>
  );
}
