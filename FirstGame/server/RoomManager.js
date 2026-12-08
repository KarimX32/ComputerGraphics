import crypto from 'node:crypto';
import { encode, decode } from '../shared/protocol.js';
import { ROOM_CODE_LEN, ROOM_CODE_CHARS, TICK_RATE, RECONNECT_GRACE } from '../shared/constants.js';
import { Room } from './Room.js';

let nextClientId = 1;

export function generateCode(exists, rand = Math.random) {
  for (let tries = 0; tries < 1000; tries++) {
    let c = '';
    for (let i = 0; i < ROOM_CODE_LEN; i++) c += ROOM_CODE_CHARS[Math.floor(rand() * ROOM_CODE_CHARS.length)];
    if (!exists(c)) return c;
  }
  throw new Error('could not allocate room code');
}

/** One connected browser tab. */
export class Client {
  constructor(ws, mgr) {
    this.ws = ws;
    this.mgr = mgr;
    this.id = nextClientId++;
    this.token = crypto.randomBytes(12).toString('hex');
    this.name = 'Player';
    this.room = null;
    this.alive = true;
    this.lastMsg = Date.now();
    this.rtt = 0.08;
    this.sendQueue = [];
  }

  send(msg) {
    if (this.ws.readyState !== 1) return;
    const buf = encode(msg);
    const { fakeLag, jitter } = this.mgr.opts;
    if (fakeLag > 0) {
      const delay = (fakeLag / 2 + Math.random() * jitter) * 1000;
      // keep ordering: never deliver earlier than the previous packet
      const at = Math.max(Date.now() + delay, this._lastAt || 0);
      this._lastAt = at;
      setTimeout(() => this.ws.readyState === 1 && this.ws.send(buf), at - Date.now());
    } else this.ws.send(buf);
  }
}

export class RoomManager {
  constructor(opts = {}) {
    this.opts = { fakeLag: 0, jitter: 0, ...opts };
    this.rooms = new Map();
    this.tokens = new Map(); // token -> { roomCode, playerId, expires }
    this.tick = 0;
    this.startLoop();
  }

  count() { return this.rooms.size; }

  onConnection(ws, req) {
    const client = new Client(ws, this);
    ws.on('message', (data) => {
      client.lastMsg = Date.now();
      let msg;
      try { msg = decode(data); } catch { return; }
      if (!msg || typeof msg.t !== 'string') return;
      const deliver = () => {
        try { this.handle(client, msg); } catch (err) { console.error('handler error', msg.t, err); }
      };
      if (this.opts.fakeLag > 0) {
        const at = Math.max(Date.now() + (this.opts.fakeLag / 2 + Math.random() * this.opts.jitter) * 1000, client._inAt || 0);
        client._inAt = at;
        setTimeout(deliver, at - Date.now());
      } else deliver();
    });
    ws.on('close', () => {
      client.alive = false;
      if (client.room) client.room.onDisconnect(client);
    });
    ws.on('error', () => {});
    client.send({ t: 'hi', id: client.id, token: client.token, tickRate: TICK_RATE });
  }

  handle(client, msg) {
    switch (msg.t) {
      case 'ping':
        client.send({ t: 'pong', c: msg.c, s: Date.now() });
        if (typeof msg.rtt === 'number') client.rtt = Math.min(1, Math.max(0, msg.rtt));
        return;
      case 'name':
        client.name = cleanName(msg.name);
        if (client.room) client.room.onRename(client);
        return;
      case 'create': {
        if (client.room) client.room.leave(client);
        client.name = cleanName(msg.name || client.name);
        const code = generateCode((c) => this.rooms.has(c));
        const room = new Room(code, this);
        this.rooms.set(code, room);
        room.join(client);
        console.log(`room ${code} created by ${client.name}`);
        return;
      }
      case 'join': {
        const code = String(msg.code || '').toUpperCase().replace(/[^A-Z0-9]/g, '');
        const room = this.rooms.get(code);
        client.name = cleanName(msg.name || client.name);
        if (!room) return client.send({ t: 'err', msg: `Room ${code || '?'} not found` });
        if (client.room && client.room !== room) client.room.leave(client);
        // reconnect with a token?
        if (msg.token && room.tryReconnect(client, msg.token)) return;
        const err = room.canJoin(client);
        if (err) return client.send({ t: 'err', msg: err });
        room.join(client);
        return;
      }
      case 'leave':
        if (client.room) client.room.leave(client);
        client.send({ t: 'left' });
        return;
      default:
        if (client.room) client.room.onMessage(client, msg);
    }
  }

  removeRoom(room) {
    this.rooms.delete(room.code);
    console.log(`room ${room.code} closed`);
  }

  startLoop() {
    const stepMs = 1000 / TICK_RATE;
    let next = performance.now();
    const loop = () => {
      const now = performance.now();
      let steps = 0;
      while (now >= next && steps < 5) {
        this.tick++;
        for (const room of this.rooms.values()) {
          try { room.update(); } catch (err) { console.error(`room ${room.code} update error`, err); }
        }
        next += stepMs;
        steps++;
      }
      if (now - next > 250) next = now; // we fell way behind: don't spiral
      this.timer = setTimeout(loop, Math.max(0, next - performance.now() - 1));
    };
    loop();
    // idle room cleanup
    this.gc = setInterval(() => {
      for (const room of this.rooms.values()) if (room.isDead()) { room.dispose(); this.removeRoom(room); }
    }, 5000);
  }

  shutdown() {
    clearTimeout(this.timer);
    clearInterval(this.gc);
    for (const room of this.rooms.values()) room.dispose();
  }
}

export function cleanName(n) {
  const s = String(n || '').replace(/[^\p{L}\p{N} _\-.]/gu, '').trim().slice(0, 16);
  return s || 'Player';
}

export { RECONNECT_GRACE };
