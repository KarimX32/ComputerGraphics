import { TEAM, SPAWN_PROTECTION } from '../../shared/constants.js';
import { CHARACTERS, defaultLoadout } from '../../shared/data/characters.js';
import { dist2 } from '../../shared/math.js';

export class BaseMode {
  constructor(match) {
    this.match = match;
    this.phase = 'live';
    this.phaseEnd = 0;
    this.winner = null;
    this.message = null;
  }

  get time() { return this.match.time; }
  get settings() { return this.match.settings; }
  get players() { return [...this.match.players.values()].filter((P) => !P.outOfMatch); }
  teamPlayers(team) { return this.players.filter((P) => P.team === team); }
  emit(ev, opts) { this.match.emit(ev, opts); }

  setPhase(name, duration) {
    this.phase = name;
    this.phaseEnd = this.time + duration;
    this.emit({ k: 'phase', ph: name, t: duration });
  }

  phaseLeft() { return Math.max(0, this.phaseEnd - this.time); }

  /** Normal kit built from the player's chosen loadout. */
  kit(P) {
    const lo = P.loadout || defaultLoadout(P.char);
    return {
      weapons: [
        { id: lo.primary, sight: lo.pSight, muzzle: lo.pMuzzle },
        { id: lo.secondary, sight: lo.sSight, muzzle: lo.sMuzzle },
        { id: 'knife' },
      ],
      gadget: lo.gadget,
      ability: this.match.modeDef.abilities !== false,
    };
  }

  maxHp(P) { return CHARACTERS[P.char]?.hp || 100; }

  gate() { return { frozen: false, canFire: true, canAbility: true, canGadget: true }; }

  spawnList(P) {
    const s = this.match.map.spawns;
    if (this.match.teamMode && P.team === TEAM.A) return s.A;
    if (this.match.teamMode && P.team === TEAM.B) return s.B;
    return s.FFA;
  }

  /** Picks the spawn furthest from living enemies (and not on top of anyone). */
  spawnPoint(P) {
    const list = this.spawnList(P);
    const others = this.players.filter((Q) => Q !== P && Q.alive && Q.sim);
    let best = list[0], bestScore = -Infinity;
    for (const sp of list) {
      let minEnemy = 999, minAny = 999;
      for (const Q of others) {
        const d = dist2(sp, Q.sim.m);
        minAny = Math.min(minAny, d);
        if (this.match.isEnemy(P, Q)) minEnemy = Math.min(minEnemy, d);
      }
      const score = (this.match.teamMode ? 0 : minEnemy) + (minAny < 1.2 ? -1000 : 0) + Math.random() * 2;
      if (score > bestScore) { bestScore = score; best = sp; }
    }
    return best;
  }

  spawn(P, opts = {}) {
    this.match.respawn(P, this.spawnPoint(P), opts);
  }

  start() {
    for (const P of this.players) this.spawn(P);
  }

  update() {}

  /** Generic timed respawn helper. */
  scheduleRespawn(P, delay) {
    P.respawnAt = this.time + delay;
  }

  tickRespawns() {
    for (const P of this.players) {
      if (!P.alive && P.respawnAt && this.time >= P.respawnAt) this.spawn(P, { protect: SPAWN_PROTECTION });
    }
  }

  onKill() {}
  modifyDamage(Q, amount) { return amount; }
  hud() { return { ph: this.phase, t: +this.phaseLeft().toFixed(1) }; }
  results() { return { winner: this.winner }; }

  finish(winner, message) {
    if (this.match.finished) return;
    this.winner = winner;
    this.message = message;
    this.emit({ k: 'end', w: winner, msg: message });
    // short delay so clients can see the final moment
    this.phase = 'over';
    this.phaseEnd = this.time + 3;
    this.overAt = this.time + 3;
  }

  checkOver() {
    if (this.phase === 'over' && this.time >= this.overAt) this.match.end();
  }
}
