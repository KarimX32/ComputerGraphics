// BoomGL game server: serves the built client and hosts WebSocket rooms on one port.
import http from 'node:http';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import fs from 'node:fs';
import sirv from 'sirv';
import { WebSocketServer } from 'ws';
import { RoomManager } from './RoomManager.js';
import { GAME_NAME, VERSION } from '../shared/constants.js';

const args = Object.fromEntries(process.argv.slice(2).map((a) => {
  const [k, v] = a.replace(/^--/, '').split('=');
  return [k, v === undefined ? true : v];
}));

const PORT = Number(args.port || process.env.SERVER_PORT || process.env.PORT || 3000);
const HOST = process.env.HOST || '0.0.0.0';
const root = path.dirname(fileURLToPath(import.meta.url));
const dist = path.join(root, '..', 'client', 'dist');

const fakeLag = Number(args.fakelag || 0) / 1000;
const jitter = Number(args.jitter || 0) / 1000;

const serveStatic = fs.existsSync(dist)
  ? sirv(dist, { single: true, gzip: true, brotli: true, maxAge: 3600, immutable: false })
  : null;

const server = http.createServer((req, res) => {
  if (req.url === '/health') {
    res.writeHead(200, { 'content-type': 'application/json' });
    res.end(JSON.stringify({ ok: true, game: GAME_NAME, version: VERSION, rooms: rooms.count() }));
    return;
  }
  if (serveStatic) return serveStatic(req, res);
  res.writeHead(200, { 'content-type': 'text/plain' });
  res.end(`${GAME_NAME} server running. Client not built — run "npm run build" or use "npm run dev" (Vite on :5173).`);
});

const wss = new WebSocketServer({ server, path: '/ws', maxPayload: 64 * 1024, perMessageDeflate: false });
const rooms = new RoomManager({ fakeLag, jitter });

wss.on('connection', (ws, req) => {
  ws.binaryType = 'nodebuffer';
  rooms.onConnection(ws, req);
});

server.listen(PORT, HOST, () => {
  console.log(`[${GAME_NAME}] v${VERSION} listening on http://${HOST}:${PORT}  (ws path /ws)`);
  if (fakeLag) console.log(`[${GAME_NAME}] fake lag ${fakeLag * 1000}ms ± ${jitter * 1000}ms`);
  if (!serveStatic) console.log(`[${GAME_NAME}] client/dist not found — static files disabled (dev mode)`);
});

const shutdown = () => {
  console.log('shutting down');
  rooms.shutdown();
  server.close(() => process.exit(0));
  setTimeout(() => process.exit(0), 1500).unref();
};
process.on('SIGINT', shutdown);
process.on('SIGTERM', shutdown);
