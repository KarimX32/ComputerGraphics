// Relic Rush — extract relic coins from vaults (hold E for 1.3s). Several vaults are open at once and
// new ones keep appearing all match, so there are always more coins around than a team needs.
// Any coin (vault or dropped) left alone for 30s vanishes.
// Win: most coins when the host-set timer (3-5 min) runs out; a tie goes to sudden death where the
// next coin extracted wins. A team holding 6+ coins and more than the enemy for 10s wins early.
// Dying drops every coin you carry; anyone can extract them.
import { BaseMode } from './BaseMode.js';
import { TEAM, BTN, SPAWN_PROTECTION } from '../../shared/constants.js';
import { dist3 } from '../../shared/math.js';

export const EXTRACT_TIME = 1.3;
export const WIN_COINS = 6;
export const HOLD_TIME = 10;
export const COIN_LIFE = 30; // seconds an untouched coin stays before vanishing
export const VAULT_EVERY = 4; // seconds between new vaults while below the cap
const RESPAWN = 4;
const REACH = 1.9;

/** Pure countdown rule: returns the team that is currently "holding", or -1. */
export function holdingTeam(a, b) {
  if (a >= WIN_COINS && a > b) return TEAM.A;
  if (b >= WIN_COINS && b > a) return TEAM.B;
  return -1;
}

/** Pure time-up rule: the team with more coins wins whatever the count; equal → -1 (sudden death). */
export function timeUpWinner(a, b) {
  if (a > b) return TEAM.A;
  if (b > a) return TEAM.B;
  return -1;
}

/** How many vaults may be open at once: more players → more vaults. */
export function maxVaults(players) {
  return Math.max(3, Math.min(5, 2 + Math.ceil(players / 2)));
}

export class RelicRush extends BaseMode {
  constructor(match) {
    super(match);
    this.nextVaultAt = 0;
    this.hold = -1;
    this.holdEnd = 0;
    this.sudden = false;
  }

  start() {
    super.start();
    this.setPhase('live', (this.settings.time || 4) * 60);
    this.nextVaultAt = this.time + 1.5;
    this.firstVault = true;
  }

  teamCoins(team) { return this.teamPlayers(team).reduce((s, P) => s + P.coins, 0); }

  coinEnts() {
    const out = [];
    for (const e of this.match.ents.values()) if (e.kind === 'vault' || e.kind === 'relic') out.push(e);
    return out;
  }

  vaults() { return this.coinEnts().filter((e) => e.kind === 'vault'); }

  spawnVault() {
    const pts = this.match.map.coinPoints;
    const taken = this.vaults();
    // stay away from open vaults and from where living players stand right now
    const score = (p) => {
      let s = Math.random() * 6;
      for (const v of taken) s += Math.min(dist3(p, v), 25);
      for (const P of this.players) if (P.alive && P.sim) s += Math.min(dist3(p, P.sim.m), 8) * 0.3;
      if (taken.some((v) => dist3(p, v) < 6)) s -= 100;
      return s;
    };
    let best = null, bs = -Infinity;
    for (const p of pts) { const s = score(p); if (s > bs) { bs = s; best = p; } }
    if (!best) return;
    this.match.spawnEnt({ kind: 'vault', x: best.x, y: best.y, z: best.z, prog: 0, dieAt: this.time + COIN_LIFE });
    this.emit({ k: 'vault', x: best.x, y: best.y, z: best.z, first: this.firstVault ? 1 : 0 });
    this.firstVault = false;
  }

  dropCoins(P, pos) {
    const n = P.coins;
    P.coins = 0;
    for (let i = 0; i < n; i++) {
      const a = (i / Math.max(1, n)) * Math.PI * 2 + Math.random() * 0.5;
      const r = n === 1 ? 0 : 0.7 + Math.random() * 0.8;
      let x = pos.x + Math.cos(a) * r, z = pos.z + Math.sin(a) * r;
      const blocked = this.match.world.raycast(pos.x, pos.y + 0.5, pos.z, x - pos.x, 0, z - pos.z, r + 0.3, (b) => b.mat !== 'invis');
      if (blocked) { x = pos.x; z = pos.z; }
      const down = this.match.world.raycast(x, pos.y + 1, z, 0, -1, 0, 30, (b) => b.mat !== 'invis');
      const y = down ? pos.y + 1 - down.t : pos.y;
      this.match.spawnEnt({ kind: 'relic', x, y, z, prog: 0, dieAt: this.time + COIN_LIFE });
    }
    if (n > 0) this.emit({ k: 'drop', n, x: pos.x, y: pos.y, z: pos.z });
  }

  onKill(Q, killer, info, pos) {
    if (killer) killer.stats.score += 5;
    this.dropCoins(Q, pos);
    this.scheduleRespawn(Q, RESPAWN);
  }

  onLeave(P) {
    if (P.sim) this.dropCoins(P, P.sim.m);
  }

  onCommand(P, cmd) {
    if (!P.alive || this.phase === 'over') return;
    const m = P.sim.m;
    const holding = !!(cmd.buttons & BTN.INTERACT);
    if (!holding) { P.extract = null; return; }
    const speed = Math.hypot(m.vx, m.vz);
    if (speed > 1.6 || !m.ground) { P.extract = null; return; }
    // find the closest extractable thing
    let target = null, bd = REACH;
    for (const e of this.match.ents.values()) {
      if (e.kind !== 'vault' && e.kind !== 'relic') continue;
      const d = dist3({ x: m.x, y: m.y + 0.5, z: m.z }, { x: e.x, y: e.y + 0.4, z: e.z });
      if (d < bd) { bd = d; target = e; }
    }
    if (!target) { P.extract = null; return; }
    if (!P.extract || P.extract.id !== target.id) {
      P.extract = { id: target.id, t: 0 };
      this.emit({ k: 'extract', id: P.id, e: target.id });
    }
    P.extract.t += 1 / 60;
    target.prog = Math.max(target.prog || 0, P.extract.t / EXTRACT_TIME);
    if (P.extract.t >= EXTRACT_TIME) {
      this.match.removeEnt(target);
      P.coins++;
      P.stats.score += 3;
      P.extract = null;
      this.emit({ k: 'coin', id: P.id, x: target.x, y: target.y, z: target.z, n: P.coins });
      if (this.sudden && P.team >= 0) this.finish(P.team, `${P.team === TEAM.A ? 'ALPHA' : 'BRAVO'} grabbed the deciding relic!`);
    }
  }

  update() {
    this.checkOver();
    if (this.phase === 'over') return;
    this.tickRespawns();
    const ents = this.coinEnts();
    for (const e of ents) {
      const busy = this.players.some((P) => P.extract && P.extract.id === e.id);
      // fade extraction progress on abandoned targets
      if (!busy && e.prog > 0) e.prog = 0;
      // an untouched coin vanishes after COIN_LIFE (never while someone is extracting it)
      if (busy) e.dieAt = Math.max(e.dieAt, this.time + 1);
      else if (this.time >= e.dieAt) {
        this.match.removeEnt(e);
        this.emit({ k: 'coinGone', x: e.x, y: e.y, z: e.z });
      }
    }
    const open = ents.filter((e) => e.kind === 'vault' && this.match.ents.has(e.id)).length;
    const cap = maxVaults(this.players.filter((P) => !P.spectator).length);
    if (open >= cap) this.nextVaultAt = Math.max(this.nextVaultAt, this.time + 1);
    else if (this.time >= this.nextVaultAt) {
      this.spawnVault();
      // refill quickly when the map is nearly empty, steadily otherwise
      this.nextVaultAt = this.time + (open + 1 < 2 ? 1.5 : VAULT_EVERY);
    }

    const a = this.teamCoins(TEAM.A), b = this.teamCoins(TEAM.B);
    if (!this.sudden) {
      const h = holdingTeam(a, b);
      if (h !== this.hold) {
        this.hold = h;
        this.holdEnd = this.time + HOLD_TIME;
        this.emit({ k: 'hold', team: h });
      }
      if (h >= 0 && this.time >= this.holdEnd) {
        return this.finish(h, `${h === TEAM.A ? 'ALPHA' : 'BRAVO'} held the relics!`);
      }
      if (this.time >= this.phaseEnd) {
        const w = timeUpWinner(a, b);
        if (w >= 0) return this.finish(w, `Time — ${w === TEAM.A ? 'ALPHA' : 'BRAVO'} has more relics (${Math.max(a, b)}-${Math.min(a, b)})`);
        // tie: sudden death, the next relic extracted decides it
        this.sudden = true;
        this.hold = -1;
        this.emit({ k: 'sudden' });
      }
    }
  }

  netEnt(e, base) {
    return base.concat([+(e.prog || 0).toFixed(2), +Math.max(0, (e.dieAt || 0) - this.time).toFixed(1)]);
  }

  hud(P) {
    const a = this.teamCoins(TEAM.A), b = this.teamCoins(TEAM.B);
    const vs = this.vaults().map((v) => [v.x, v.y, v.z]);
    return {
      ph: this.phase, t: this.sudden ? -1 : +this.phaseLeft().toFixed(0), co: [a, b], hold: this.hold,
      hl: this.hold >= 0 ? +Math.max(0, this.holdEnd - this.time).toFixed(1) : -1,
      ex: P.extract ? +(P.extract.t / EXTRACT_TIME).toFixed(2) : 0,
      vs, sd: this.sudden ? 1 : 0,
    };
  }

  results() {
    return { winner: this.winner, score: [this.teamCoins(TEAM.A), this.teamCoins(TEAM.B)], message: this.message };
  }
}

export { SPAWN_PROTECTION };
