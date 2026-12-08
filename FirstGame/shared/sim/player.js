// Shared per-player simulation step (movement + weapons + predicted abilities).
// The server runs this authoritatively; the client runs it for prediction and replay.
import { BTN, DT, PLAYER_HEIGHT } from '../constants.js';
import { CHARACTERS } from '../data/characters.js';
import { GADGETS } from '../data/gadgets.js';
import { createMoveState, stepMove, eyeHeight } from '../physics/movement.js';
import { createWeaponState, stepWeapon, startReload, adsDuration, currentSpread } from './weapons.js';
import { viewDir } from '../math.js';
import { WEAPONS } from '../data/weapons.js';

const WEAPON_EQUIP = Object.fromEntries(Object.values(WEAPONS).map((w) => [w.id, w.equip]));

/**
 * kit: { weapons: [{id, sight, muzzle}], gadget: id|null, ability: bool }
 */
export function createPlayerSim(charId, kit, x = 0, y = 0, z = 0) {
  const c = CHARACTERS[charId] || CHARACTERS.blitz;
  const ab = c.ability;
  return {
    char: c.id,
    m: createMoveState(x, y, z),
    weapons: kit.weapons.map((w) => createWeaponState(w.id, w.sight, w.muzzle)),
    slot: 0,
    equipT: 0.3,
    adsT: 0,
    time: 0,
    shotCount: 0,
    prevButtons: 0,
    ab: { id: kit.ability === false ? null : ab.id, charges: ab.charges, max: ab.charges, cd: 0, cdMax: ab.cooldown },
    gadget: kit.gadget ? { id: kit.gadget, count: GADGETS[kit.gadget].count, cook: 0, cooking: false } : null,
    speedMult: c.speed,
  };
}

export function activeWeapon(ps) {
  return ps.weapons[ps.slot] || null;
}

/** Compact clone used for prediction snapshots. */
export function clonePlayerSim(ps) {
  return {
    ...ps,
    m: { ...ps.m },
    weapons: ps.weapons.map((w) => ({ ...w })),
    ab: { ...ps.ab },
    gadget: ps.gadget ? { ...ps.gadget } : null,
  };
}

export function abilityReady(ps) {
  return ps.ab.id && ps.ab.charges > 0;
}

function consumeAbility(ps) {
  ps.ab.charges--;
  if (ps.ab.cd <= 0) ps.ab.cd = ps.ab.cdMax;
}

/**
 * Step one player by one fixed tick.
 * cmd: { buttons, yaw, pitch, slot }
 * opts: { world, playerId, events[], canFire, canAbility, canGadget, frozen, replay }
 */
export function stepPlayer(ps, cmd, opts) {
  const dt = DT;
  const events = opts.events || [];
  const b = cmd.buttons | 0;
  const pb = ps.prevButtons;
  ps.time += dt;
  ps.m.frozen = !!opts.frozen;

  // ---- ability cooldown/charges
  const ab = ps.ab;
  if (ab.id && ab.charges < ab.max) {
    ab.cd -= dt;
    if (ab.cd <= 0) {
      ab.charges++;
      ab.cd = ab.charges < ab.max ? ab.cdMax : 0;
    }
  }

  // ---- weapon switching
  if (cmd.slot !== undefined && cmd.slot !== ps.slot && ps.weapons[cmd.slot]) {
    const cur = activeWeapon(ps);
    if (cur) { cur.reloadT = 0; cur.burst = 0; cur.spin = 0; }
    ps.slot = cmd.slot;
    const nw = activeWeapon(ps);
    ps.equipT = nw ? Math.max(0.15, equipTime(nw)) : 0;
    events.push({ type: 'switch', slot: ps.slot });
  }
  if (ps.equipT > 0) ps.equipT = Math.max(0, ps.equipT - dt);

  const ws = activeWeapon(ps);

  // ---- ADS
  const adsHeld = !!(b & BTN.ADS) && ws && (!ws.reloadT || ws.reloadT <= 0) && !ps.m.grap;
  const adsDur = ws ? adsDuration(ws) : 0.2;
  ps.adsT = Math.max(0, Math.min(1, ps.adsT + (adsHeld ? dt / adsDur : -dt / (adsDur * 0.8))));

  // ---- gadget: hold G to cook/aim, release to throw
  if (ps.gadget && opts.canGadget !== false) {
    const g = ps.gadget;
    const def = GADGETS[g.id];
    if ((b & BTN.GADGET) && g.count > 0 && !g.cooking) { g.cooking = true; g.cook = 0; }
    if (g.cooking) {
      g.cook += dt;
      const released = !(b & BTN.GADGET);
      const overcooked = g.id === 'grenade' && g.cook >= def.fuse;
      if (released || overcooked) {
        g.cooking = false;
        g.count--;
        events.push({ type: 'gadget', g: g.id, cook: g.cook, yaw: cmd.yaw, pitch: cmd.pitch });
      }
    }
  }

  // ---- ability activation (edge triggered)
  if ((b & BTN.ABILITY) && !(pb & BTN.ABILITY) && opts.canAbility !== false && abilityReady(ps)) {
    const id = ab.id;
    if (id === 'dash') {
      let f = 0, r = 0;
      if (b & BTN.FWD) f++;
      if (b & BTN.BACK) f--;
      if (b & BTN.RIGHT) r++;
      if (b & BTN.LEFT) r--;
      if (!f && !r) f = 1;
      const sy = Math.sin(cmd.yaw), cy = Math.cos(cmd.yaw);
      let dx = -sy * f + cy * r, dz = -cy * f - sy * r;
      const l = Math.hypot(dx, dz);
      const def = CHARACTERS[ps.char].ability;
      ps.m.dashX = dx / l; ps.m.dashZ = dz / l;
      ps.m.dashT = def.duration; ps.m.dashSpeed = def.distance / def.duration;
      ps.m.grap = false;
      consumeAbility(ps);
      events.push({ type: 'ability', id });
    } else if (id === 'grapple') {
      const def = CHARACTERS[ps.char].ability;
      const d = viewDir(cmd.yaw, cmd.pitch);
      const ey = ps.m.y + eyeHeight(ps.m);
      const hit = opts.world.raycast(ps.m.x, ey, ps.m.z, d.x, d.y, d.z, def.range, (bx) => bx.mat !== 'invis');
      if (hit) {
        ps.m.grap = true;
        ps.m.gx = ps.m.x + d.x * (hit.t - 0.4) + hit.nx * 0.2;
        ps.m.gy = ey + d.y * (hit.t - 0.4) + hit.ny * 0.2;
        ps.m.gz = ps.m.z + d.z * (hit.t - 0.4) + hit.nz * 0.2;
        ps.m.grapSpeed = def.pull;
        ps.m.ground = false;
        ps.m.vy = Math.max(ps.m.vy, 2);
        consumeAbility(ps);
        events.push({ type: 'ability', id, x: ps.m.gx, y: ps.m.gy, z: ps.m.gz });
      } else {
        events.push({ type: 'abilityFail', id });
      }
    } else {
      // server-resolved abilities (barrier, pulse, mend, cloak, slug)
      consumeAbility(ps);
      events.push({ type: 'ability', id, yaw: cmd.yaw, pitch: cmd.pitch });
    }
  }

  // ---- weapon
  if (ws) {
    const fireOk = opts.canFire !== false && ps.equipT <= 0 && !(ps.gadget && ps.gadget.cooking) && ps.m.dashT <= 0;
    const ctx = {
      time: ps.time, dt, buttons: b, prevButtons: pb, playerId: opts.playerId,
      shotCount: ps.shotCount, events, canFire: fireOk,
    };
    const before = events.length;
    const ox = ps.m.x, oy = ps.m.y + eyeHeight(ps.m), oz = ps.m.z;
    const spread = currentSpread(ws, ps.adsT, Math.hypot(ps.m.vx, ps.m.vz), ps.m.ground || ps.m.onLadder);
    const shots = stepWeapon(ws, ctx);
    ps.shotCount += shots;
    for (let i = before; i < events.length; i++) {
      const e = events[i];
      if (e.type === 'shot' || e.type === 'melee') {
        e.ox = ox; e.oy = oy; e.oz = oz; e.yaw = cmd.yaw; e.pitch = cmd.pitch; e.spread = spread;
      }
    }
  }

  // ---- movement
  const speedMult = ps.speedMult * (ws ? weaponMoveMult(ws) : 1.05);
  stepMove(ps.m, cmd, opts.world, { speedMult, ads: ps.adsT > 0.5 }, dt);

  ps.prevButtons = b;
  return events;
}

function equipTime(ws) {
  return ws ? (WEAPON_EQUIP[ws.id] ?? 0.4) : 0.2;
}

function weaponMoveMult(ws) { return WEAPONS[ws.id].moveMult; }

export { startReload, PLAYER_HEIGHT };
