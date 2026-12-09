import react from '@vitejs/plugin-react';
import type { IncomingMessage, ServerResponse } from 'node:http';
import { defineConfig, type Connect, type Plugin } from 'vite';

// The controller sends no CORS headers: /device/<host>/<path> forwards to http://<host>/<path>

const HOST_PATTERN = /^[a-z0-9.-]+(:\d{1,5})?$/i;

async function readBody(req: IncomingMessage): Promise<Buffer> {
  const chunks: Buffer[] = [];
  for await (const chunk of req) chunks.push(chunk as Buffer);
  return Buffer.concat(chunks);
}

function deviceProxyMiddleware(): Connect.NextHandleFunction {
  return async (req: IncomingMessage, res: ServerResponse) => {
    const send = (status: number, text: string) => {
      res.statusCode = status;
      res.setHeader('Content-Type', 'text/plain');
      res.end(text);
    };

    // Not for other sites open in the same browser
    const site = req.headers['sec-fetch-site'];
    if (site !== undefined && site !== 'same-origin' && site !== 'none') return send(403, 'Cross-site requests are not proxied');

    const match = /^\/([^/?]+)(\/[^#]*)?$/.exec(req.url ?? '');
    const host = match ? decodeURIComponent(match[1]) : '';
    if (!match || !HOST_PATTERN.test(host)) return send(400, 'Expected /device/<host>/<path>');

    const method = req.method ?? 'GET';
    try {
      const body = method === 'GET' || method === 'HEAD' ? undefined : await readBody(req);
      const headers: Record<string, string> = {};
      if (body?.length) headers['Content-Type'] = req.headers['content-type'] ?? 'text/plain';
      if (req.headers.authorization) headers.Authorization = req.headers.authorization;

      const upstream = await fetch(`http://${host}${match[2] ?? '/'}`, {
        method,
        body: body?.length ? new Uint8Array(body) : undefined,
        headers,
        signal: AbortSignal.timeout(200_000),
      });

      res.statusCode = upstream.status;
      res.setHeader('Content-Type', upstream.headers.get('content-type') ?? 'text/plain');
      res.setHeader('Cache-Control', 'no-store');
      res.end(Buffer.from(await upstream.arrayBuffer()));
    } catch (error) {
      send(502, `Could not reach ${host}: ${error instanceof Error ? error.message : String(error)}`);
    }
  };
}

function deviceProxy(): Plugin {
  return {
    name: 'domotech-device-proxy',
    configureServer(server) {
      server.middlewares.use('/device', deviceProxyMiddleware());
    },
    configurePreviewServer(server) {
      server.middlewares.use('/device', deviceProxyMiddleware());
    },
  };
}

export default defineConfig({
  plugins: [react(), deviceProxy()],
  clearScreen: false,
  server: {
    port: 5173,
    strictPort: true,
    host: '127.0.0.1',
  },
  envPrefix: ['VITE_', 'TAURI_ENV_'],
  build: {
    target: 'es2022',
    sourcemap: true,
  },
});
