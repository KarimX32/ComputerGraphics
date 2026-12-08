// Target Range — laser blasters only. Targets pop up on a curved LED wall; the first valid hit
// scores. Targets get faster, smaller and more numerous as the clock runs down.
import { BaseMode } from './BaseMode.js';
import { TEAM } from '../../shared/constants.js';
import { rangeWallPoint, BOOTH_X } from '../../shared/maps/range.js';

const CLAIM_WINDOW = 0.1;
const MAX_LATENCY_CREDIT = 0.15;
const lerp = (a, b, t) => a + (b - a) * t;

export class TargetRange extends BaseMode {
  constructor(match) {
    super(match);
    this.nextSpawn = 0;
    this.teamScore = [0, 0];
  }

  kit() {
    return { weapons: [{ id: 'laser', sight: 'reddot' }], gadget: null, ability: false };
  }

  start() {
    // one booth per player
    const list = this.players;
    list.forEach((P, i) => {
      P.booth = i % BOOTH_X.length;
    });
    for (const P of list) this.spawn(P, { protect: 0 });
    this.duration = (this.settings.time || 2) * 60;
    this.setPhase('count', 3);
  }

  spawnPoint(P) {
    const sp = this.match.map.spawns.FFA[P.booth ?? 0];
    return sp;
  }

  gate() {
    return { frozen: false, canFire: this.phase === 'live', canAbility: false, canGadget: false };
  }

  modifyDamage() { return 0; }

  progress() {
    if (this.phase !== 'live') return 0;
    return Math.min(1, 1 - this.phaseLeft() / this.duration);
  }

  spawnTarget() {
    const f = this.progress();
    const active = [...this.match.ents.values()].filter((e) => e.kind === 'target' && e.state === 0).length;
    const maxActive = Math.floor(lerp(3, 12, f));
    if (active >= maxActive) return;
    const r = Math.random();
    const tk = f > 0.12 && r < 0.1 ? 2 : r > 0.92 ? 1 : 0; // 2 = decoy, 1 = gold
    const size = lerp(1.15, 0.5, f) * (tk === 1 ? 0.75 : 1);
    const moving = Math.random() < (f > 0.25 ? lerp(0.1, 0.65, f) : 0);
    const u = 0.06 + Math.random() * 0.88, v = 0.08 + Math.random() * 0.84;
    const spd = moving ? lerp(0.05, 0.16, f) : 0;
    const ang = Math.random() * Math.PI * 2;
    const p = rangeWallPoint(u, v);
    this.match.spawnEnt({
      kind: 'target', u, v, du: Math.cos(ang) * spd, dv: Math.sin(ang) * spd * 0.6, x: p.x, y: p.y, z: p.z, a: p.a,
      shape: Math.random() < 0.5 ? 0 : 1, size, tk, state: 0, dieAt: this.time + lerp(4.5, 2.2, f), claims: [], by: 0,
    });
  }

  stepEnt(e) {
    if (e.kind !== 'target') return;
    if (e.state === 0) {
      if (e.du || e.dv) {
        e.u += e.du / 60; e.v += e.dv / 60;
        if (e.u < 0.05 || e.u > 0.95) e.du *= -1;
        if (e.v < 0.06 || e.v > 0.94) e.dv *= -1;
        const p = rangeWallPoint(e.u, e.v);
        e.x = p.x; e.y = p.y; e.z = p.z; e.a = p.a;
      }
      if (this.time >= e.dieAt) { e.state = 3; e.fadeAt = this.time + 0.3; }
    } else if (e.state === 1 && this.time >= e.resolveAt) {
      // award to the earliest claim
      e.claims.sort((a, b) => a.t - b.t);
      const winner = this.match.players.get(e.claims[0].pid);
      const pts = e.tk === 1 ? 3 : e.tk === 2 ? -1 : 1;
      if (winner) {
        winner.stats.score += pts;
        if (this.match.teamMode && winner.team !== TEAM.NONE) this.teamScore[winner.team] += pts;
      }
      e.by = winner ? winner.id : 0;
      e.state = 2;
      e.fadeAt = this.time + 0.35;
      this.emit({ k: 'tgt', id: e.id, by: e.by, pts, x: e.x, y: e.y, z: e.z });
    } else if ((e.state === 2 || e.state === 3) && this.time >= e.fadeAt) {
      this.match.removeEnt(e);
    }
  }

  rayTargets(o, d, maxT) {
    let best = null;
    for (const e of this.match.ents.values()) {
      if (e.kind !== 'target' || (e.state !== 0 && e.state !== 1)) continue;
      const nx = -Math.sin(e.a), nz = Math.cos(e.a);
      const denom = d.x * nx + d.z * nz;
      if (Math.abs(denom) < 1e-5) continue;
      const t = ((e.x - o.x) * nx + (e.z - o.z) * nz) / denom;
      if (t <= 0 || t >= maxT || (best && t >= best.t)) continue;
      const px = o.x + d.x * t - e.x, py = o.y + d.y * t - e.y, pz = o.z + d.z * t - e.z;
      const lx = px * Math.cos(e.a) + pz * Math.sin(e.a);
      const inside = e.shape === 0 ? lx * lx + py * py <= e.size * e.size : Math.abs(lx) <= e.size * 1.15 && Math.abs(py) <= e.size * 0.75;
      if (inside) best = { t, ent: e };
    }
    return best;
  }

  onTargetHit(P, e) {
    if (this.phase !== 'live') return;
    const credit = Math.min(MAX_LATENCY_CREDIT, (P.member.client.rtt || 0) / 2);
    const t = this.time - credit;
    if (e.state === 0) {
      e.state = 1;
      e.resolveAt = this.time + CLAIM_WINDOW;
      e.claims.push({ pid: P.id, t });
      this.emit({ k: 'sfx', s: 'tgthit', x: e.x, y: e.y, z: e.z });
    } else if (e.state === 1 && !e.claims.some((c) => c.pid === P.id)) {
      e.claims.push({ pid: P.id, t });
    }
  }

  update() {
    this.checkOver();
    if (this.phase === 'count' && this.time >= this.phaseEnd) {
      this.setPhase('live', this.duration);
      this.nextSpawn = this.time;
    } else if (this.phase === 'live') {
      if (this.time >= this.nextSpawn) {
        this.spawnTarget();
        if (Math.random() < this.progress() * 0.5) this.spawnTarget();
        this.nextSpawn = this.time + lerp(1.1, 0.28, this.progress());
      }
      if (this.time >= this.phaseEnd) {
        for (const e of [...this.match.ents.values()]) if (e.kind === 'target') this.match.removeEnt(e);
        if (this.match.teamMode) {
          const [a, b] = this.teamScore;
          this.finish(a === b ? -1 : a > b ? TEAM.A : TEAM.B, a === b ? 'Draw' : `${a > b ? 'ALPHA' : 'BRAVO'} wins ${Math.max(a, b)}-${Math.min(a, b)}`);
        } else {
          const r = [...this.players].sort((x, y) => y.stats.score - x.stats.score);
          const tied = !r[0] || (r[1] && r[1].stats.score === r[0].stats.score);
          this.finish(tied ? -1 : r[0].id, tied ? 'Draw' : `${r[0].name} wins with ${r[0].stats.score} points`);
        }
      }
    }
  }

  netEnt(e, base) {
    return base.concat([e.shape, +e.size.toFixed(2), e.tk, e.state, +e.a.toFixed(3), e.by || 0]);
  }

  hud(P) {
    return {
      ph: this.phase, t: +this.phaseLeft().toFixed(1), my: P.stats.score, ts: this.match.teamMode ? this.teamScore : null,
      sc: this.players.map((Q) => [Q.id, Q.stats.score]),
    };
  }

  results() {
    return { winner: this.winner, score: this.match.teamMode ? this.teamScore : null, ffa: !this.match.teamMode, message: this.message };
  }
}
