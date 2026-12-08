// Team Showdown — round-based elimination. First to 4 rounds; at 3-3 it becomes first to 5.
import { BaseMode } from './BaseMode.js';
import { TEAM, SPAWN_PROTECTION } from '../../shared/constants.js';

const FREEZE = 5;
const ROUND = 120;
const POST = 4;

/** Rounds needed to win given the current score. */
export function roundTarget(score) {
  return score[0] >= 3 && score[1] >= 3 ? 5 : 4;
}

/** Winning team index or -1. */
export function seriesWinner(score) {
  const target = roundTarget(score);
  if (score[0] >= target && score[0] > score[1]) return TEAM.A;
  if (score[1] >= target && score[1] > score[0]) return TEAM.B;
  return -1;
}

export class TeamShowdown extends BaseMode {
  constructor(match) {
    super(match);
    this.score = [0, 0];
    this.round = 0;
    this.roundWinner = -1;
  }

  start() {
    this.startRound();
  }

  startRound() {
    this.round++;
    this.roundWinner = -1;
    for (const P of this.players) this.spawn(P, { protect: 0 });
    for (const e of [...this.match.ents.values()]) this.match.removeEnt(e);
    this.setPhase('freeze', FREEZE);
    this.emit({ k: 'roundstart', r: this.round });
  }

  allowLoadoutSwap() { return this.phase === 'freeze'; }

  gate() {
    if (this.phase === 'freeze') return { frozen: true, canFire: false, canAbility: false, canGadget: false };
    if (this.phase === 'post' || this.phase === 'over') return { frozen: false, canFire: true, canAbility: true, canGadget: true };
    return { frozen: false, canFire: true, canAbility: true, canGadget: true };
  }

  alive(team) { return this.teamPlayers(team).filter((P) => P.alive).length; }
  hpSum(team) { return this.teamPlayers(team).reduce((s, P) => s + (P.alive ? P.hp : 0), 0); }

  update() {
    this.checkOver();
    if (this.phase === 'freeze' && this.time >= this.phaseEnd) {
      for (const P of this.players) if (P.alive) P.protectT = SPAWN_PROTECTION;
      this.setPhase('live', ROUND);
    } else if (this.phase === 'live') {
      const hasA = this.teamPlayers(TEAM.A).length > 0, hasB = this.teamPlayers(TEAM.B).length > 0;
      const a = this.alive(TEAM.A), b = this.alive(TEAM.B);
      if (hasA && hasB) {
        if (a === 0 && b === 0) return this.endRound(-1, 'Both teams wiped — replay');
        if (a === 0) return this.endRound(TEAM.B, 'BRAVO eliminated ALPHA');
        if (b === 0) return this.endRound(TEAM.A, 'ALPHA eliminated BRAVO');
      } else if (!hasA && !hasB) {
        return this.finish(-1, 'Everyone left');
      } else if ((hasA && a === 0) || (hasB && b === 0)) {
        // practice with only one team: dying ends the round with no score change
        return this.endRound(-1, 'Practice round over');
      }
      if (this.time >= this.phaseEnd) {
        if (!hasA || !hasB) return this.endRound(hasA ? TEAM.A : TEAM.B, 'Time — round to the only team');
        if (a !== b) return this.endRound(a > b ? TEAM.A : TEAM.B, 'Time — more players alive');
        const ha = this.hpSum(TEAM.A), hb = this.hpSum(TEAM.B);
        if (Math.abs(ha - hb) > 0.5) return this.endRound(ha > hb ? TEAM.A : TEAM.B, 'Time — more health remaining');
        return this.endRound(-1, 'Dead even — round replayed');
      }
    } else if (this.phase === 'post' && this.time >= this.phaseEnd) {
      const w = seriesWinner(this.score);
      if (w >= 0) return this.finish(w, `${w === TEAM.A ? 'ALPHA' : 'BRAVO'} wins ${this.score[0]}-${this.score[1]}`);
      this.startRound();
    }
  }

  endRound(team, reason) {
    if (team >= 0) this.score[team]++;
    this.roundWinner = team;
    for (const P of this.players) {
      if (team >= 0 && P.team === team) P.stats.score += 10;
    }
    this.emit({ k: 'round', w: team, sc: [...this.score], msg: reason, target: roundTarget(this.score) });
    this.setPhase('post', POST);
  }

  onKill(Q, killer) {
    if (killer) killer.stats.score += 5;
  }

  modifyDamage(Q, amount) {
    if (this.phase === 'freeze') return 0;
    return amount;
  }

  hud() {
    return {
      ph: this.phase, t: +this.phaseLeft().toFixed(1), sc: this.score, r: this.round, tg: roundTarget(this.score),
      al: [this.alive(TEAM.A), this.alive(TEAM.B)], rw: this.roundWinner,
    };
  }

  results() {
    return { winner: this.winner, score: this.score, message: this.message };
  }
}
