// Free For All — most kills when the host-set timer (3-7 min) runs out.
import { BaseMode } from './BaseMode.js';

const RESPAWN = 3;

export class FreeForAll extends BaseMode {
  start() {
    super.start();
    this.setPhase('live', (this.settings.time || 5) * 60);
  }

  onKill(Q, killer) {
    if (killer) killer.stats.score += 10;
    this.scheduleRespawn(Q, RESPAWN);
  }

  ranking() {
    return [...this.players].sort((a, b) => (b.stats.k - a.stats.k) || (a.stats.d - b.stats.d) || (b.stats.dmg - a.stats.dmg));
  }

  update() {
    this.checkOver();
    if (this.phase === 'over') return;
    this.tickRespawns();
    if (this.time >= this.phaseEnd) {
      const [top, second] = this.ranking();
      const tied = !top || (second && second.stats.k === top.stats.k && second.stats.d === top.stats.d);
      this.finish(tied ? -1 : top.id, tied ? 'Draw' : `${top.name} wins with ${top.stats.k} kills`);
    }
  }

  hud(P) {
    const r = this.ranking();
    const lead = r[0];
    return {
      ph: this.phase, t: +this.phaseLeft().toFixed(0), lead: lead ? [lead.id, lead.stats.k] : null,
      rank: r.indexOf(P) + 1, of: r.length,
    };
  }

  results() {
    return { winner: this.winner, ffa: true, message: this.message };
  }
}
