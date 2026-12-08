// Prop Hunt — props disguise as map objects (F), lock rotation (R) and whistle (Z).
// Two hits kill a prop. Hunters lose 10 HP for every shot at a fake (decor) prop.
// Two rounds with sides swapped; most points wins.
import { BaseMode } from './BaseMode.js';
import { TEAM, BTN, SPAWN_PROTECTION } from '../../shared/constants.js';
import { PROPS } from '../../shared/data/props.js';
import { viewDir } from '../../shared/math.js';
import { eyeHeight } from '../../shared/physics/movement.js';

export const PROP_HIT_DAMAGE = 50; // 2 hits on a 100 HP prop
export const DECOY_PENALTY = 10;
const POST = 6;
const HUNTER_RESPAWN = 5;

export class PropHunt extends BaseMode {
  // no health regen: the 2-hit prop rule and the decoy penalty must stick
  get regen() { return false; }

  constructor(match) {
    super(match);
    this.round = 0;
    this.points = [0, 0];
    this.found = 0;
    this.nextAuto = 0;
  }

  get propTeam() { return this.round === 1 ? TEAM.A : TEAM.B; }

  start() { this.startRound(); }

  startRound() {
    this.round++;
    this.found = 0;
    for (const e of [...this.match.ents.values()]) this.match.removeEnt(e);
    for (const P of this.players) {
      P.role = P.team === this.propTeam ? 'prop' : 'hunter';
      P.whistleAt = 0;
      this.spawn(P, { protect: 0 });
    }
    this.match.room.broadcast({ t: 'roles', roles: this.players.map((P) => [P.id, P.role, P.team]) });
    this.total = this.players.filter((P) => P.role === 'prop').length;
    this.setPhase('hide', (this.settings.hide || 1) * 60);
    this.emit({ k: 'roundstart', r: this.round });
  }

  kit(P) {
    if (P.role === 'prop') return { weapons: [], gadget: null, ability: false };
    const k = super.kit(P);
    if (P.char === 'echo') k.ability = false;
    return k;
  }

  maxHp() { return 100; }

  gate(P) {
    if (P.role === 'hunter' && this.phase === 'hide') return { frozen: true, canFire: false, canAbility: false, canGadget: false };
    if (P.role === 'prop') return { frozen: false, canFire: false, canAbility: false, canGadget: false };
    return { frozen: false, canFire: this.phase === 'seek', canAbility: true, canGadget: this.phase === 'seek' };
  }

  modifyDamage(Q, amount, attacker, info) {
    if (info.w === 'guilt') return amount;
    if (this.phase !== 'seek') return 0;
    if (Q.role === 'prop' && attacker && attacker.role === 'hunter') {
      this.emit({ k: 'yelp', id: Q.id, x: Q.sim.m.x, y: Q.sim.m.y + 0.5, z: Q.sim.m.z });
      return PROP_HIT_DAMAGE;
    }
    return 0;
  }

  onDecoyShot(P) {
    if (P.role !== 'hunter' || this.phase !== 'seek' || !P.alive) return;
    this.match.damage(P, DECOY_PENALTY, P, { w: 'guilt', ignoreProtect: true, kind: 'guilt' });
  }

  onCommand(P, cmd, prevButtons) {
    if (P.role !== 'prop' || !P.alive) return;
    const b = cmd.buttons;
    const edge = (bit) => (b & bit) && !(prevButtons & bit);
    const m = P.sim.m;
    if (edge(BTN.TRANSFORM)) {
      const d = viewDir(cmd.yaw, cmd.pitch);
      const ey = m.y + eyeHeight(m);
      const hit = this.match.world.raycast(m.x, ey, m.z, d.x, d.y, d.z, 7, (bx) => bx.mat !== 'invis');
      if (hit && hit.box.prop !== undefined) {
        const src = this.match.map.props[hit.box.prop];
        const def = PROPS[src.type];
        const s = src.scale || 1;
        const hw = Math.max(0.2, Math.min(0.9, (Math.max(def.size[0], def.size[2]) * s) / 2));
        const h = Math.max(0.3, def.size[1] * s);
        if (this.match.world.free(m.x - hw, m.y + 0.02, m.z - hw, m.x + hw, m.y + h, m.z + hw)) {
          this.match.setProp(P, { type: src.type, rot: src.rot || 0, hw, h, locked: false, scale: s });
          this.emit({ k: 'morph', id: P.id, type: src.type, x: m.x, y: m.y, z: m.z });
        } else {
          this.emit({ k: 'sfx', s: 'deny', x: m.x, y: m.y, z: m.z }, { to: P.id });
        }
      }
    }
    if (P.prop) {
      if (edge(BTN.LOCKROT)) P.prop.locked = !P.prop.locked;
      if (!P.prop.locked) P.prop.rot = cmd.yaw;
    }
    if (edge(BTN.WHISTLE) && this.time >= (P.whistleAt || 0)) {
      P.whistleAt = this.time + 1;
      this.whistle(P);
    }
  }

  whistle(P) {
    const m = P.sim.m;
    P.stats.score += 1;
    this.emit({ k: 'whistle', id: P.id, x: m.x, y: m.y + 0.8, z: m.z, n: Math.floor(Math.random() * 3) });
  }

  onKill(Q, killer) {
    if (Q.role === 'prop') {
      this.found++;
      if (killer) killer.stats.score += 10;
      this.match.setProp(Q, null);
      this.emit({ k: 'found', id: Q.id, by: killer?.id || 0 });
    } else {
      this.scheduleRespawn(Q, HUNTER_RESPAWN);
    }
  }

  propsLeft() { return this.players.filter((P) => P.role === 'prop' && P.alive).length; }

  endRound(allFound) {
    const hunterTeam = this.propTeam === TEAM.A ? TEAM.B : TEAM.A;
    const survivors = this.propsLeft();
    this.points[this.propTeam] += survivors;
    let bonus = 0;
    if (allFound) bonus = Math.floor(this.phaseLeft() / 30);
    this.points[hunterTeam] += this.found + bonus;
    for (const P of this.players) if (P.role === 'prop' && P.alive) P.stats.score += 15;
    this.emit({
      k: 'round', w: allFound ? hunterTeam : survivors > 0 ? this.propTeam : -1, sc: [...this.points],
      msg: allFound ? `All props found! +${bonus} time bonus` : `${survivors} prop(s) survived`,
    });
    this.setPhase('post', POST);
  }

  update() {
    this.checkOver();
    if (this.phase === 'over') return;
    this.tickRespawns();
    if (this.phase === 'hide' && this.time >= this.phaseEnd) {
      for (const P of this.players) if (P.alive && P.role === 'hunter') P.protectT = SPAWN_PROTECTION;
      this.setPhase('seek', (this.settings.seek || 4) * 60);
      this.nextAuto = this.time + (this.settings.autoWhistle || 0);
    } else if (this.phase === 'seek') {
      if (this.settings.autoWhistle > 0 && this.time >= this.nextAuto) {
        this.nextAuto = this.time + this.settings.autoWhistle;
        for (const P of this.players) if (P.role === 'prop' && P.alive) this.whistle(P);
      }
      if (this.total > 0 && this.propsLeft() === 0) return this.endRound(true);
      if (this.total === 0 || this.time >= this.phaseEnd) return this.endRound(false);
    } else if (this.phase === 'post' && this.time >= this.phaseEnd) {
      if (this.round >= 2) {
        const [a, b] = this.points;
        return this.finish(a === b ? -1 : a > b ? TEAM.A : TEAM.B, a === b ? `Draw ${a}-${b}` : `${a > b ? 'ALPHA' : 'BRAVO'} wins ${Math.max(a, b)}-${Math.min(a, b)}`);
      }
      this.startRound();
    }
  }

  hud(P) {
    return {
      ph: this.phase, t: +this.phaseLeft().toFixed(0), r: this.round, pts: this.points, role: P.role,
      left: this.propsLeft(), tot: this.total, pt: this.propTeam, locked: P.prop?.locked ? 1 : 0,
      wcd: P.whistleAt ? +Math.max(0, P.whistleAt - this.time).toFixed(1) : 0,
    };
  }

  results() {
    return { winner: this.winner, score: this.points, message: this.message };
  }
}
