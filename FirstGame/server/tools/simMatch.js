// Runs a whole bot-only match in-process, faster than real time, and prints a summary.
//   node server/tools/simMatch.js --mode=ffa --diff=normal --n=6 [--time=3] [--hide=1 --seek=3]
//   BOTDEBUG=<characterId> prints that bot's state every second
import { Room } from '../Room.js';
import { PHASE } from '../../shared/protocol.js';
import { TICK_RATE } from '../../shared/constants.js';
import { sanitizeSettings } from '../../shared/data/modes.js';
import { sanitizeLoadout } from '../../shared/data/characters.js';

const args = Object.fromEntries(process.argv.slice(2).map((a) => {
  const [k, v] = a.replace(/^--/, '').split('=');
  return [k, v === undefined ? true : v];
}));
const mode = args.mode || 'ffa';
const room = new Room('SIM00', { opts: {} });
room.broadcast = () => {};
room.mode = mode;
const raw = {};
for (const k of ['time', 'hide', 'seek', 'autoWhistle']) if (args[k] !== undefined) raw[k] = Number(args[k]);
room.settings = sanitizeSettings(mode, raw);
room.botDifficulty = args.diff || 'normal';
const n = Number(args.n || 6);
for (let i = 0; i < n; i++) room.addBot();
// --chars=blitz,rook,...  --primary=scatter  force picks (for debugging a loadout)
if (args.chars) {
  const chars = String(args.chars).split(',');
  let k = 0;
  const orig = room.botPick.bind(room);
  room.botPick = (m) => {
    orig(m);
    const c = chars[k++ % chars.length];
    m.char = c;
    m.loadout = sanitizeLoadout(c, { ...m.loadout, primary: args.primary || m.loadout.primary });
  };
}
room.startRoll(null);
if (args.map) room.mapId = args.map;

let ticks = 0, matchTicks = 0, worst = 0, total = 0;
const kills = [];
const maxTicks = TICK_RATE * 60 * Number(args.max || 25);
let lastPhase = room.phase;
const counts = {};
let maxOpen = 0;
while (ticks < maxTicks) {
  const t0 = performance.now();
  room.update();
  const dt = performance.now() - t0;
  ticks++;
  if (room.phase === PHASE.MATCH && room.match) {
    matchTicks++; total += dt; worst = Math.max(worst, dt);
    for (const ev of room.match.events) {
      if (ev.k === 'kill') kills.push(ev);
      else counts[ev.k] = (counts[ev.k] || 0) + 1;
    }
    let open = 0;
    for (const e of room.match.ents.values()) if (e.kind === 'vault') open++;
    maxOpen = Math.max(maxOpen, open);
    room.match.events.length = 0;
  }
  if (room.phase !== lastPhase) {
    console.log(`[${(ticks / TICK_RATE).toFixed(1)}s] phase -> ${room.phase}${room.mapId ? ' (' + room.mapId + ')' : ''}`);
    lastPhase = room.phase;
    if (room.phase === PHASE.RESULTS) break;
  }
}
const r = room.results;
console.log(`match time ${(matchTicks / TICK_RATE).toFixed(0)}s  avg tick ${(total / Math.max(1, matchTicks)).toFixed(3)}ms  worst ${worst.toFixed(1)}ms  kills ${kills.length}`);
const byW = {};
for (const k of kills) { const key = (k.a === k.v || !k.a ? 'self/' : '') + k.w; byW[key] = (byW[key] || 0) + 1; }
console.log('deaths by cause:', JSON.stringify(byW));
if (mode === 'relic') console.log(`relic events: vaults ${counts.vault || 0}, coins extracted ${counts.coin || 0}, coins expired ${counts.coinGone || 0}, drops ${counts.drop || 0}, sudden death ${counts.sudden || 0}, max vaults open ${maxOpen}`);
if (r) {
  console.log('winner', r.winner, r.message || '', r.score ? 'score ' + JSON.stringify(r.score) : '');
  for (const p of r.players) console.log(`  ${p.name.padEnd(12)} team ${p.team} ${p.char.padEnd(8)} ${(p.role || '').padEnd(7)} K ${p.k} D ${p.d} dmg ${p.dmg} score ${p.score}`);
} else console.log('no results (timed out) phase', room.phase);
process.exit(0);
