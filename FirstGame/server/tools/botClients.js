// Headless bot players for load / flow testing.
//   node server/tools/botClients.js --n=3                 -> bots create a room and start (host = bot 1)
//   node server/tools/botClients.js --room=ABCDE --n=5    -> bots join an existing room
//   options: --url=ws://localhost:3000/ws --mode=ffa --shoot
//            --fill[=easy|normal|hard]  host fills the free slots with server AI bots
import WebSocket from 'ws';
import { encode, decode } from '../../shared/protocol.js';
import { BTN } from '../../shared/constants.js';
import { CHARACTER_IDS } from '../../shared/data/characters.js';

const args = Object.fromEntries(process.argv.slice(2).map((a) => {
  const [k, v] = a.replace(/^--/, '').split('=');
  return [k, v === undefined ? true : v];
}));
const URL = args.url || 'ws://localhost:3000/ws';
const N = Number(args.n || 2);
const MODE = args.mode || null;
let roomCode = args.room || null;

function bot(i) {
  return new Promise((resolve) => {
    const ws = new WebSocket(URL);
    ws.binaryType = 'nodebuffer';
    const state = { id: 0, phase: null, seq: 0, yaw: Math.random() * 6, snaps: 0, room: null, me: null };
    const send = (m) => ws.readyState === 1 && ws.send(encode(m));
    let inputTimer = null;
    ws.on('message', (buf) => {
      const msg = decode(buf);
      switch (msg.t) {
        case 'hi':
          state.id = msg.id;
          if (!roomCode && i === 0) send({ t: 'create', name: `Bot${i + 1}` });
          else {
            const wait = setInterval(() => {
              if (roomCode) { clearInterval(wait); send({ t: 'join', code: roomCode, name: `Bot${i + 1}` }); }
            }, 100);
          }
          break;
        case 'joined':
          roomCode = msg.code;
          state.id = msg.id;
          console.log(`bot${i + 1} joined ${msg.code} as #${msg.id}`);
          resolve(state);
          break;
        case 'room': {
          const prev = state.phase;
          state.phase = msg.phase;
          state.room = msg;
          if (prev !== msg.phase) console.log(`bot${i + 1} phase -> ${msg.phase}${msg.mapId ? ' (' + msg.mapId + ')' : ''}`);
          if (msg.phase === 'select' && prev !== 'select') {
            const ch = CHARACTER_IDS[(i * 3) % CHARACTER_IDS.length];
            send({ t: 'char', char: ch });
            setTimeout(() => send({ t: 'ready', ready: true }), 300 + i * 200);
          }
          if (msg.phase === 'lobby' && prev && prev !== 'lobby' && args.once) process.exit(0);
          break;
        }
        case 'match':
          setTimeout(() => send({ t: 'loaded' }), 200 + Math.random() * 500);
          if (!inputTimer) {
            inputTimer = setInterval(() => {
              state.seq++;
              state.yaw += (Math.random() - 0.5) * 0.2;
              let b = BTN.FWD;
              if (Math.random() < 0.02) b |= BTN.JUMP;
              if (args.shoot && Math.random() < 0.5) b |= BTN.FIRE;
              send({ t: 'in', c: [[state.seq, b, state.yaw, 0, 0, state.lastTick || 0]] });
            }, 1000 / 60);
          }
          break;
        case 's':
          state.snaps++;
          state.lastTick = msg.k - 6;
          state.me = msg.me;
          if (state.snaps % 150 === 0) {
            const m = msg.me?.sim?.m;
            console.log(`bot${i + 1} tick ${msg.k} ack ${msg.a} hp ${msg.me?.hp} pos ${m ? [m.x, m.y, m.z].map((v) => v.toFixed(1)).join(',') : 'dead'} hud ${JSON.stringify(msg.m)}`);
          }
          for (const ev of msg.ev || []) if (ev.k === 'kill' || ev.k === 'round' || ev.k === 'end') console.log(`bot${i + 1} event`, JSON.stringify(ev));
          break;
        case 'results':
          console.log(`bot${i + 1} RESULTS`, JSON.stringify(msg.results).slice(0, 1500));
          break;
        case 'err':
          console.log(`bot${i + 1} error: ${msg.msg}`);
          break;
      }
    });
    ws.on('close', () => console.log(`bot${i + 1} disconnected`));
    state.send = send;
  });
}

const bots = [];
for (let i = 0; i < N; i++) {
  bots.push(await bot(i));
}
if (!args.room) {
  const host = bots[0];
  if (MODE) host.send({ t: 'mode', mode: MODE, settings: args.time ? { time: Number(args.time) } : {} });
  if (MODE === 'showdown' || !MODE) host.send({ t: 'shuffle' });
  if (args.fill) {
    host.send({ t: 'botdiff', d: args.fill === true ? 'normal' : args.fill });
    host.send({ t: 'fillbots' });
  }
  setTimeout(() => host.send({ t: 'start' }), 500);
}
