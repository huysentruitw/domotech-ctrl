// Tauri: native HTTP plugin. Browser: the Vite dev server's /device/<host> proxy. Either way, no CORS needed.

export class DeviceError extends Error {
  constructor(
    message: string,
    public readonly status?: number,
  ) {
    super(message);
    this.name = 'DeviceError';
  }
}

export interface DeviceResponse {
  status: number;
  ok: boolean;
  text: string;
}

export interface DeviceRequest {
  method?: 'GET' | 'POST';
  body?: string | Uint8Array<ArrayBuffer>;
  password?: string;
  timeoutMs?: number;
}

export function headersFor(request: DeviceRequest): Record<string, string> {
  const headers: Record<string, string> = {};
  if (request.body !== undefined) headers['Content-Type'] = typeof request.body === 'string' ? 'text/plain' : 'application/octet-stream';
  if (request.password) headers.Authorization = `Bearer ${request.password}`;
  return headers;
}

export const isTauri = (): boolean => typeof window !== 'undefined' && '__TAURI_INTERNALS__' in window;

type FetchFn = (input: string, init?: RequestInit) => Promise<Response>;

let tauriFetch: Promise<FetchFn> | null = null;

async function getFetch(): Promise<FetchFn> {
  if (!isTauri()) return fetch.bind(window);
  tauriFetch ??= import('@tauri-apps/plugin-http').then((module) => module.fetch as FetchFn);
  return tauriFetch;
}

function urlFor(host: string, path: string): string {
  return isTauri() ? `http://${host}${path}` : `/device/${encodeURIComponent(host)}${path}`;
}

// The controller serves one request at a time
let queue: Promise<unknown> = Promise.resolve();

export function deviceRequest(host: string, path: string, request: DeviceRequest = {}): Promise<DeviceResponse> {
  const run = async (): Promise<DeviceResponse> => {
    const fetchFn = await getFetch();
    const method = request.method ?? 'GET';

    let response: Response;
    try {
      response = await fetchFn(urlFor(host, path), {
        method,
        body: request.body,
        headers: headersFor(request),
        signal: AbortSignal.timeout(request.timeoutMs ?? 10_000),
      });
    } catch (error) {
      const reason = error instanceof Error && error.name === 'TimeoutError' ? 'timed out' : 'is unreachable';
      throw new DeviceError(`The controller at ${host} ${reason}`);
    }

    const text = await response.text();
    return { status: response.status, ok: response.ok, text };
  };

  const result = queue.then(run, run);
  queue = result.catch(() => undefined);
  return result;
}

export async function deviceCall(host: string, path: string, request: DeviceRequest = {}): Promise<string> {
  const response = await deviceRequest(host, path, request);
  if (!response.ok) {
    throw new DeviceError(response.text.trim() || `Request failed with status ${response.status}`, response.status);
  }
  return response.text;
}
