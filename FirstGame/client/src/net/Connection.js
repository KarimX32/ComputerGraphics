import { encode, decode } from '../../../shared/protocol.js';

/** WebSocket wrapper with a tiny event emitter and RTT measurement. */
export class Connection {
  constructor() {
    this.ws = null;
    this.handlers = new Map();
    this.rtt = 0.08;
    this.serverOffset = 0;
    this.open = false;
    this.id = 0;
    this.token = null;
    this.retry = 0;
  }

  url() {
    const env = import.meta.env?.VITE_SERVER_URL;
    if (env) return env;
    const proto = location.protocol === 'https:' ? 'wss' : 'ws';
    return `${proto}://${location.host}/ws`;
  }

  connect() {
    return new Promise((resolve, reject) => {
      const ws = new WebSocket(this.url());
      ws.binaryType = 'arraybuffer';
      this.ws = ws;
      let settled = false;
      ws.onopen = () => {
        this.open = true;
        this.retry = 0;
        this.pingTimer = setInterval(() => this.send({ t: 'ping', c: performance.now(), rtt: this.rtt }), 1000);
      };
      ws.onmessage = (e) => {
        let msg;
        try { msg = decode(e.data); } catch (err) { console.warn('bad packet', err); return; }
        if (msg.t === 'hi') {
          this.id = msg.id;
          this.token = msg.token;
          if (!settled) { settled = true; resolve(); }
        } else if (msg.t === 'pong') {
          const rtt = (performance.now() - msg.c) / 1000;
          this.rtt = this.rtt * 0.8 + rtt * 0.2;
        }
        this.emit(msg.t, msg);
      };
      ws.onclose = () => {
        this.open = false;
        clearInterval(this.pingTimer);
        this.emit('close', {});
        if (!settled) { settled = true; reject(new Error('Could not connect to the game server')); }
      };
      ws.onerror = () => {};
    });
  }

  send(msg) {
    if (this.ws && this.ws.readyState === 1) this.ws.send(encode(msg));
  }

  on(type, fn) {
    if (!this.handlers.has(type)) this.handlers.set(type, new Set());
    this.handlers.get(type).add(fn);
    return () => this.handlers.get(type).delete(fn);
  }

  emit(type, msg) {
    const set = this.handlers.get(type);
    if (set) for (const fn of [...set]) fn(msg);
    const all = this.handlers.get('*');
    if (all) for (const fn of [...all]) fn(msg);
  }
}
