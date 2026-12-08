// Deterministic weapon state machine shared by client prediction and the server.
import { BTN } from '../constants.js';
import { WEAPONS } from '../data/weapons.js';
import { SIGHTS, MUZZLES, defaultSight } from '../data/attachments.js';
import { hash2, shotSpread } from '../rng.js';
import { spreadDir } from '../math.js';

export function createWeaponState(id, sight, muzzle) {
  const w = WEAPONS[id];
  return {
    id,
    sight: sight && w.sights.includes(sight) ? sight : defaultSight(w),
    muzzle: muzzle && w.muzzles.includes(muzzle) ? muzzle : 'none',
    ammo: w.mag,
    reserve: w.infinite ? 0 : w.reserve,
    next: 0, // time when next shot is allowed
    reloadT: 0, // remaining reload time (0 = not reloading)
    burst: 0, // remaining burst shots
    burstNext: 0,
    spin: 0,
    pump: 0, // pump/bolt cycle animation remaining
    heat: 0, // consecutive shot counter for recoil growth
  };
}

export function weaponDef(ws) { return WEAPONS[ws.id]; }

export function canReload(ws) {
  const w = WEAPONS[ws.id];
  return w.mag > 0 && !w.infinite && ws.ammo < w.mag && ws.reserve > 0 && ws.reloadT <= 0;
}

export function startReload(ws) {
  const w = WEAPONS[ws.id];
  if (!canReload(ws)) return false;
  ws.reloadT = w.reloadPerShell ? w.reload : w.reload;
  ws.burst = 0;
  return true;
}

/** Current total spread for a weapon (radians). */
export function currentSpread(ws, adsT, hspeed, ground) {
  const w = WEAPONS[ws.id];
  let s = w.spreadHip + (w.spreadAds - w.spreadHip) * adsT;
  // moving costs accuracy only above a slow walk, and aiming down sights removes most of it
  const mv = Math.max(0, Math.min(1, (hspeed - 1.2) / 4.4));
  s += w.spreadMove * mv * mv * (1 - adsT * 0.7);
  if (!ground) s += w.spreadAir * (1 - adsT * 0.3);
  // small bloom for long sprays (the recoil pattern does most of the work)
  s += Math.min(ws.heat, 10) * w.spreadHip * 0.025 * (1 - adsT * 0.8);
  return s;
}

export function adsDuration(ws) {
  const w = WEAPONS[ws.id];
  return w.adsTime * (SIGHTS[ws.sight]?.adsTimeMult || 1);
}

export function damageFor(ws, zone, dist) {
  const w = WEAPONS[ws.id];
  const [full, minAt, minMul] = w.falloff;
  let fall = 1;
  if (dist > full) fall = dist >= minAt ? minMul : 1 - (1 - minMul) * ((dist - full) / (minAt - full));
  let dmg = w.damage;
  if (zone === 0) dmg = w.headDamage || w.damage * 2;
  else if (zone === 2) dmg = w.damage * (w.legMult || 0.75);
  return dmg * fall * (MUZZLES[ws.muzzle]?.damageMult || 1);
}

export function recoilFor(ws) {
  const w = WEAPONS[ws.id];
  const mul = MUZZLES[ws.muzzle]?.recoilMult || 1;
  const v = Math.min(w.kickMax, w.kick + w.kickGrow * ws.heat) * mul;
  return { v, h: w.kickH * mul };
}

/**
 * Step a single weapon. Returns number of shots fired this step (and pushes shot events).
 * ctx: { time, dt, buttons, prevButtons, playerId, shotCount, events, canFire }
 */
export function stepWeapon(ws, ctx) {
  const w = WEAPONS[ws.id];
  const t = ctx.time;
  const b = ctx.buttons, pb = ctx.prevButtons;
  const pressed = (b & BTN.FIRE) && !(pb & BTN.FIRE);
  const held = !!(b & BTN.FIRE);
  if (ws.pump > 0) ws.pump = Math.max(0, ws.pump - ctx.dt);

  // heat cools when not firing
  if (!held && t > ws.next + 0.12) ws.heat = Math.max(0, ws.heat - ctx.dt * 12);

  // ---- reload progress
  if (ws.reloadT > 0) {
    if (w.reloadPerShell && pressed && ws.ammo > 0) {
      ws.reloadT = 0; // interrupt shell reload to fire
    } else {
      ws.reloadT -= ctx.dt;
      if (ws.reloadT <= 0) {
        if (w.reloadPerShell) {
          ws.ammo++; ws.reserve--;
          ctx.events.push({ type: 'shell', w: ws.id });
          if (ws.ammo < w.mag && ws.reserve > 0) ws.reloadT = w.reload;
          else ws.reloadT = 0;
        } else {
          const need = w.mag - ws.ammo;
          const take = Math.min(need, ws.reserve);
          ws.ammo += take; ws.reserve -= take;
          ws.reloadT = 0;
        }
      }
      return 0;
    }
  }

  if ((b & BTN.RELOAD) && !(pb & BTN.RELOAD)) {
    if (startReload(ws)) { ctx.events.push({ type: 'reload', w: ws.id, e: ws.ammo <= 0 ? 1 : 0 }); return 0; }
  }

  if (!ctx.canFire) { ws.burst = 0; return 0; }

  // auto reload: an empty magazine reloads by itself once the last shot has finished cycling
  if (w.mag > 0 && !w.infinite && ws.ammo <= 0 && ws.burst === 0 && t >= ws.next && ws.pump <= 0) {
    if (startReload(ws)) { ctx.events.push({ type: 'reload', w: ws.id, e: 1, auto: 1 }); return 0; }
  }

  const interval = 60 / w.rpm;
  let shots = 0;

  const fireOne = () => {
    if (w.mag > 0 && !w.infinite && ws.ammo <= 0) {
      ws.burst = 0;
      if (pressed) {
        if (startReload(ws)) ctx.events.push({ type: 'reload', w: ws.id, e: 1 });
        else ctx.events.push({ type: 'dry', w: ws.id });
      }
      return false;
    }
    if (w.mag > 0 && !w.infinite) ws.ammo--;
    const seed = hash2(ctx.playerId * 7919 + 17, ctx.shotCount + shots);
    ctx.events.push({ type: 'shot', w: ws.id, seed, n: ctx.shotCount + shots, heat: ws.heat });
    ws.heat++;
    shots++;
    if (w.fire === 'pump' || w.fire === 'bolt') ws.pump = interval * 0.9;
    return true;
  };

  if (w.fire === 'melee') {
    if (held && t >= ws.next) {
      ws.next = t + interval;
      ctx.events.push({ type: 'melee', w: ws.id });
    }
    return 0;
  }

  if (w.fire === 'burst') {
    if (ws.burst > 0 && t >= ws.burstNext) {
      if (fireOne()) {
        ws.burst--;
        ws.burstNext = t + interval;
        if (ws.burst === 0) ws.next = t + w.burstDelay;
      } else ws.burst = 0;
    } else if (ws.burst === 0 && held && t >= ws.next) {
      ws.burst = w.burst;
      if (fireOne()) { ws.burst--; ws.burstNext = t + interval; if (ws.burst === 0) ws.next = t + w.burstDelay; }
      else ws.burst = 0;
    }
    return shots;
  }

  if (w.fire === 'auto') {
    if (w.spinUp) {
      ws.spin = held ? Math.min(w.spinUp, ws.spin + ctx.dt) : Math.max(0, ws.spin - ctx.dt * 2);
      if (ws.spin < w.spinUp) return 0;
    }
    if (held && t >= ws.next) {
      if (fireOne()) ws.next = Math.max(t, ws.next) + interval;
      // keep cadence exact over long sprays without letting it bank up shots
      if (ws.next < t) ws.next = t + interval;
    } else if (pressed && ws.ammo <= 0 && w.mag > 0) {
      fireOne();
    }
    return shots;
  }

  // semi / pump / bolt: edge triggered, with a small input buffer
  if (pressed) ws.queued = t + 0.12;
  if (ws.queued && t <= ws.queued && t >= ws.next) {
    ws.queued = 0;
    if (fireOne()) ws.next = t + interval;
  }
  return shots;
}

/** Direction vectors for every pellet of a shot event (identical on client and server). */
export function pelletDirs(ev) {
  const w = WEAPONS[ev.w];
  const offs = shotSpread(ev.seed, w.pellets, ev.spread);
  return offs.map(([dx, dy]) => spreadDir(ev.yaw, ev.pitch, dx, dy));
}
