import { useEffect, useState, type KeyboardEvent } from 'react';

import { pinKey, type PinDef } from '../api/model';
import { MAX_PIN_NAME_LENGTH } from '../domain/draft';
import { useStore } from '../state/store';
import { usePinNameEdited } from './hooks';
import { modulePinLabel } from './labels';

interface Props {
  address: number;
  moduleType: string;
  pin: PinDef;
}

const defaultLabel = (moduleType: string, pin: PinDef) => modulePinLabel(moduleType, { ...pin, name: '' });

function useNameEditing({ address, pin }: Props, onDone?: () => void) {
  const rename = useStore((s) => s.renameModulePin);
  const [value, setValue] = useState(pin.name);
  useEffect(() => setValue(pin.name), [pin.name]);

  const commit = () => {
    const name = value.trim();
    if (name === pin.name || rename(address, pin, name)) onDone?.();
  };

  const onKeyDown = (event: KeyboardEvent<HTMLInputElement>) => {
    if (event.key === 'Enter') commit();
    if (event.key === 'Escape') {
      setValue(pin.name);
      onDone?.();
    }
  };

  return { value, setValue, commit, onKeyDown };
}

export function EditablePinName(props: Props) {
  const { address, moduleType, pin } = props;
  const edited = usePinNameEdited(address, pinKey(pin));
  const [editing, setEditing] = useState(false);
  const { value, setValue, commit, onKeyDown } = useNameEditing(props, () => setEditing(false));

  if (editing) {
    return (
      <input
        className="pin-name-input nodrag nopan"
        autoFocus
        value={value}
        maxLength={MAX_PIN_NAME_LENGTH}
        placeholder={defaultLabel(moduleType, pin)}
        onChange={(event) => setValue(event.target.value)}
        onBlur={commit}
        onKeyDown={onKeyDown}
        spellCheck={false}
      />
    );
  }

  return (
    <span
      className={`pin-label${pin.name ? '' : ' unnamed'}${edited ? ' edited' : ''}`}
      onDoubleClick={(event) => {
        event.stopPropagation();
        setEditing(true);
      }}
      title={edited ? 'Renamed, not applied yet. Double-click to change' : 'Double-click to name this pin'}
    >
      {pin.name || defaultLabel(moduleType, pin)}
    </span>
  );
}

export function PinNameField(props: Props) {
  const { address, moduleType, pin } = props;
  const edited = usePinNameEdited(address, pinKey(pin));
  const { value, setValue, commit, onKeyDown } = useNameEditing(props);

  return (
    <input
      className={`pin-name-field${edited ? ' edited' : ''}`}
      value={value}
      maxLength={MAX_PIN_NAME_LENGTH}
      placeholder={defaultLabel(moduleType, pin)}
      onChange={(event) => setValue(event.target.value)}
      onBlur={commit}
      onKeyDown={(event) => {
        onKeyDown(event);
        if (event.key === 'Enter') (event.target as HTMLInputElement).blur();
      }}
      spellCheck={false}
      aria-label={`Name of ${defaultLabel(moduleType, pin)}`}
    />
  );
}
