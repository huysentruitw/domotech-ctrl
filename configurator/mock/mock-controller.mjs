// A fake controller for trying the configurator: npm run mock, then open http://127.0.0.1:5173/?host=127.0.0.1:8099

import { createServer } from 'node:http';

import { createMockController } from './controller.mjs';

const PORT = Number(process.env.PORT ?? 8099);
const controller = createMockController();

createServer(async (req, res) => {
  const chunks = [];
  for await (const chunk of req) chunks.push(chunk);
  const raw = Buffer.concat(chunks);
  const body = req.headers['content-type'] === 'application/octet-stream' ? raw : raw.toString('utf8');

  const [status, text] = controller.handle(req.method ?? 'GET', req.url ?? '/', body, req.headers);

  await new Promise((resolve) => setTimeout(resolve, 40 + Math.random() * 80));
  console.log(`${req.method} ${req.url} → ${status}`);
  res.writeHead(status, { 'Content-Type': 'text/plain', Connection: 'close' });
  res.end(text);
}).listen(PORT, '127.0.0.1', () => {
  console.log(`Mock controller on http://127.0.0.1:${PORT} — open the configurator with ?host=127.0.0.1:${PORT}`);
});
