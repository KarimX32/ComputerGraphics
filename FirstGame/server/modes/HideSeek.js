// Hide & Seek — one seeker with a red-dot pistol hunts up to 5 hiders in Hollow Manor.
// The seeker waits in a sealed cage while the hiders hide. One shot finds a hider.
import { BaseMode } from './BaseMode.js';
import { TEAM, BTN } from '../../shared/constants.js';

export class HideSeek extends BaseMode {
  get regen() { return false; }

  constructor(match) {
    super(match);
    this.seekerId = 0;
    this.found = 0;
  }

  start() {
    const list = this.players;
    const pick = list.find((P) => P.id === Number(this.settings.seeker));
    const seeker = pick || list[Math.floor(Math.random() * list.length)];
    this.seekerId = seeker.id;
    for (const P of list) {
      P.role = P === seeker ? 'seeker' : 'hider';
      P.team = P === seeker ? TEAM.A : TEAM.B;
      P.light = P === seeker;
    }
    this.match.room.broadcast({ t: 'roles', roles: list.map((P) => [P.id, P.role, P.team]) });
    for (const P of list) this.spawn(P, { protect: 0 });
    this.total = list.length - 1;
    // close the cage
    for (const g of this.match.map.gates) {
      this.match.world.setDynamic('gate_' + g.id, { min: g.min, max: g.max, mat: g.mat, solid: true });
    }
    this.setPhase('hide', (this.settings.hide || 1) * 60);
  }

  spawnList(P) {
    return P.role === 'seeker' ? this.match.map.spawns.SEEK : this.match.map.spawns.FFA;
  }

  kit(P) {
    if (P.role === 'seeker') return { weapons: [{ id: 'seekerpip', sight: 'reddot' }], gadget: null, ability: false };
    return { weapons: [], gadget: null, ability: true };
  }

  gate(P) {
    if (P.role === 'seeker') return { frozen: false, canFire: this.phase === 'seek', canAbility: false, canGadget: false };
    return { frozen: false, canFire: false, canAbility: this.phase !== 'over', canGadget: false };
  }

  modifyDamage(Q, amount, attacker, info) {
    if (info.w === 'slug') return 0;
    if (Q.role === 'hider' && attacker && attacker.role === 'seeker' && this.phase === 'seek') return 9999;
    return 0;
  }

  onCommand(P, cmd, prevButtons) {
    if (P.role === 'hider' && (cmd.buttons & BTN.TRANSFORM) && !(prevButtons & BTN.TRANSFORM)) {
      P.light = !P.light;
    }
  }

  onKill(Q, killer) {
    if (Q.role === 'hider') {
      this.found++;
      if (killer) killer.stats.score += 10;
      this.emit({ k: 'found', id: Q.id, by: killer?.id || 0 });
    }
  }

  hidersLeft() { return this.players.filter((P) => P.role === 'hider' && P.alive).length; }

  update() {
    this.checkOver();
    if (this.phase === 'over') return;
    if (this.phase === 'hide' && this.time >= this.phaseEnd) {
      for (const g of this.match.map.gates) this.match.world.setDynamic('gate_' + g.id, null);
      this.emit({ k: 'sfx', s: 'gate', x: -22, y: 1, z: 23 });
      this.setPhase('seek', (this.settings.seek || 4) * 60);
    } else if (this.phase === 'seek') {
      // survival points
      if (Math.floor(this.time) !== Math.floor(this.time - 1 / 60)) {
        for (const P of this.players) if (P.role === 'hider' && P.alive) P.stats.score += 1;
      }
      const seeker = this.match.players.get(this.seekerId);
      if (!seeker) return this.finish(TEAM.B, 'The seeker left — hiders win');
      if (this.hidersLeft() === 0) return this.finish(TEAM.A, `${seeker.name} found everyone!`);
      if (this.time >= this.phaseEnd) return this.finish(TEAM.B, `${this.hidersLeft()} hider(s) survived!`);
    }
  }

  hud(P) {
    return {
      ph: this.phase, t: +this.phaseLeft().toFixed(0), left: this.hidersLeft(), tot: this.total,
      seeker: this.seekerId, role: P.role, gate: this.phase === 'hide' ? 1 : 0,
    };
  }

  results() {
    return { winner: this.winner, roles: true, message: this.message, winnerLabel: this.winner === TEAM.A ? 'SEEKER' : 'HIDERS' };
  }
}
