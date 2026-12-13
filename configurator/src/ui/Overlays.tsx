import { CircleAlert, CircleCheck, Info, X } from 'lucide-react';
import { useEffect, useRef, useState } from 'react';

import { MAX_PASSWORD_LENGTH, validatePassword } from '../api/model';
import { useStore } from '../state/store';

export function Toasts() {
  const toasts = useStore((s) => s.toasts);
  const dismiss = useStore((s) => s.dismissToast);

  return (
    <div className="toasts" aria-live="polite">
      {toasts.map((toast) => {
        const Icon = toast.kind === 'success' ? CircleCheck : toast.kind === 'error' ? CircleAlert : Info;
        return (
          <div key={toast.id} className={`toast ${toast.kind}`}>
            <Icon size={16} />
            <span>{toast.message}</span>
            <button className="icon-button" onClick={() => dismiss(toast.id)} title="Dismiss">
              <X size={14} />
            </button>
          </div>
        );
      })}
    </div>
  );
}

export function ConfirmDialog() {
  const request = useStore((s) => s.confirmRequest);
  const [typed, setTyped] = useState('');
  const inputRef = useRef<HTMLInputElement>(null);
  const confirmRef = useRef<HTMLButtonElement>(null);

  useEffect(() => {
    setTyped('');
    requestAnimationFrame(() => (inputRef.current ?? confirmRef.current)?.focus());
  }, [request]);

  if (!request) return null;

  const unlocked = !request.typeToConfirm || typed.trim() === request.typeToConfirm;

  return (
    <div className="modal-backdrop" onClick={() => request.resolve(false)} onKeyDown={(event) => event.key === 'Escape' && request.resolve(false)}>
      <form
        className="modal"
        onClick={(event) => event.stopPropagation()}
        onSubmit={(event) => {
          event.preventDefault();
          if (unlocked) request.resolve(true);
        }}
        role="alertdialog"
        aria-label={request.title}
      >
        <h2>{request.title}</h2>
        <p>{request.body}</p>
        {request.details && request.details.length > 0 && (
          <ul className="modal-details">
            {request.details.map((detail) => <li key={detail}>{detail}</li>)}
          </ul>
        )}
        {request.typeToConfirm && (
          <label className="field">
            <span className="field-label">Type <code>{request.typeToConfirm}</code> to confirm</span>
            <input ref={inputRef} value={typed} onChange={(event) => setTyped(event.target.value)} spellCheck={false} />
          </label>
        )}
        <div className="modal-actions">
          <button type="button" className="button ghost" onClick={() => request.resolve(false)}>Cancel</button>
          <button ref={confirmRef} type="submit" className={`button ${request.danger ? 'danger' : 'primary'}`} disabled={!unlocked}>
            {request.confirmLabel}
          </button>
        </div>
      </form>
    </div>
  );
}

export function PasswordDialog() {
  const request = useStore((s) => s.passwordRequest);
  const [password, setPassword] = useState('');
  const [repeated, setRepeated] = useState('');
  const inputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    setPassword('');
    setRepeated('');
    requestAnimationFrame(() => inputRef.current?.focus());
  }, [request]);

  if (!request) return null;

  const problem = request.isNewPassword ? validatePassword(password) : password === '' ? 'Enter the password' : null;
  const mismatch = !!request.isNewPassword && repeated !== password;
  const cancel = () => request.resolve(null);

  return (
    <div className="modal-backdrop" onClick={cancel} onKeyDown={(event) => event.key === 'Escape' && cancel()}>
      <form
        className="modal"
        onClick={(event) => event.stopPropagation()}
        onSubmit={(event) => {
          event.preventDefault();
          if (!problem && !mismatch) request.resolve(password);
        }}
        role="dialog"
        aria-label={request.title}
      >
        <h2>{request.title}</h2>
        <p>{request.body}</p>
        <label className="field">
          <span className="field-label">{request.isNewPassword ? 'New password' : 'Password'}</span>
          <input
            ref={inputRef}
            type="password"
            value={password}
            maxLength={request.isNewPassword ? MAX_PASSWORD_LENGTH : undefined}
            autoComplete={request.isNewPassword ? 'new-password' : 'current-password'}
            onChange={(event) => setPassword(event.target.value)}
          />
          {request.isNewPassword && password !== '' && problem && <span className="field-error">{problem}</span>}
        </label>
        {request.isNewPassword && (
          <label className="field">
            <span className="field-label">Repeat it</span>
            <input type="password" value={repeated} autoComplete="new-password" onChange={(event) => setRepeated(event.target.value)} />
            {repeated !== '' && mismatch && <span className="field-error">The passwords differ</span>}
          </label>
        )}
        <div className="modal-actions">
          <button type="button" className="button ghost" onClick={cancel}>Cancel</button>
          <button type="submit" className="button primary" disabled={!!problem || mismatch}>
            {request.confirmLabel}
          </button>
        </div>
      </form>
    </div>
  );
}
