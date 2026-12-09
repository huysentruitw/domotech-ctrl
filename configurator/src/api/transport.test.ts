import { describe, expect, it } from 'vitest';

import { headersFor } from './transport';

describe('headers', () => {
  it('sends the password as a bearer token', () => {
    expect(headersFor({ password: 's3cret' })).toEqual({ Authorization: 'Bearer s3cret' });
  });

  it('sends no Authorization header without a password', () => {
    expect(headersFor({})).toEqual({});
    expect(headersFor({ password: '' })).toEqual({});
  });

  it('marks a body as plain text', () => {
    expect(headersFor({ method: 'POST', body: '[Filter]\n', password: 's3cret' })).toEqual({
      'Content-Type': 'text/plain',
      Authorization: 'Bearer s3cret',
    });
  });

  it('marks a binary body as such', () => {
    expect(headersFor({ method: 'POST', body: new Uint8Array([0xe9, 0x00]), password: 's3cret' })).toEqual({
      'Content-Type': 'application/octet-stream',
      Authorization: 'Bearer s3cret',
    });
  });
});
