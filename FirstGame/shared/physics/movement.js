// Deterministic player movement shared by client prediction and the server simulation.
import {
  BTN, PLAYER_RADIUS, PLAYER_HEIGHT, PLAYER_CROUCH_HEIGHT, WALK_SPEED, ADS_SPEED_MULT, CROUCH_SPEED_MULT,
  JUMP_SPEED, GRAVITY, STEP_HEIGHT, GROUND_ACCEL, AIR_ACCEL, SLIDE_TIME, SLIDE_BOOST, SLIDE_FRICTION,
  LADDER_SPEED, EYE_HEIGHT, EYE_CROUCH_HEIGHT, SPRINT_MULT, ZIP_SPEED, ZIP_HANG, ZIP_REACH,
} from '../constants.js';

const EPS = 0.001;
const tmp = [];

export function createMoveState(x = 0, y = 0, z = 0) {
  return {
    x, y, z, vx: 0, vy: 0, vz: 0,
    ground: false, gmat: '', crouch: false, crouchHeld: false, jumpHeld: false, sprint: false,
    slide: 0, slideCd: 0,
    dashT: 0, dashX: 0, dashZ: 0, dashSpeed: 0,
    grap: false, gx: 0, gy: 0, gz: 0, grapSpeed: 0,
    slowT: 0, stepUp: 0, frozen: false, onLadder: false,
    zip: 0, zt: 0, zdir: 1, zipCd: 0, useHeld: false, padCd: 0, padN: 0,
    hw: PLAYER_RADIUS, // half width (props may change this)
    sh: PLAYER_HEIGHT, // standing height
  };
}

export function copyMoveState(dst, s) {
  for (const k in s) dst[k] = s[k];
  return dst;
}

export const playerHeight = (s) => (s.crouch ? Math.min(PLAYER_CROUCH_HEIGHT, s.sh) : s.sh);
export const eyeHeight = (s) => (s.sh < PLAYER_HEIGHT ? s.sh * 0.8 : s.crouch ? EYE_CROUCH_HEIGHT : EYE_HEIGHT);

function overlapList(world, s, h) {
  return world.query(s.x - s.hw, s.y, s.z - s.hw, s.x + s.hw, s.y + h, s.z + s.hw, tmp);
}

function moveHorizontal(world, s, axis, delta, h) {
  if (delta === 0) return false;
  const key = axis === 0 ? 'x' : 'z';
  const vkey = axis === 0 ? 'vx' : 'vz';
  s[key] += delta;
  let blocked = false;
  const list = overlapList(world, s, h).slice();
  for (const b of list) {
    // re-check overlap with current position
    if (!(b.max[0] > s.x - s.hw && b.min[0] < s.x + s.hw && b.max[1] > s.y && b.min[1] < s.y + h && b.max[2] > s.z - s.hw && b.min[2] < s.z + s.hw)) continue;
    const rise = b.max[1] - s.y;
    if ((s.ground || s.onLadder) && rise > 0 && rise <= STEP_HEIGHT &&
      world.free(s.x - s.hw, b.max[1] + EPS, s.z - s.hw, s.x + s.hw, b.max[1] + EPS + h, s.z + s.hw)) {
      s.y = b.max[1] + EPS;
      s.stepUp += rise;
      continue;
    }
    if (delta > 0) s[key] = b.min[axis] - s.hw - EPS;
    else s[key] = b.max[axis] + s.hw + EPS;
    s[vkey] = 0;
    blocked = true;
  }
  return blocked;
}

function moveVertical(world, s, delta, h) {
  s.y += delta;
  const list = overlapList(world, s, h).slice();
  for (const b of list) {
    if (!(b.max[0] > s.x - s.hw && b.min[0] < s.x + s.hw && b.max[1] > s.y && b.min[1] < s.y + h && b.max[2] > s.z - s.hw && b.min[2] < s.z + s.hw)) continue;
    if (delta <= 0) {
      s.y = b.max[1];
      s.vy = 0;
      s.ground = true;
      s.gmat = b.mat || '';
    } else {
      s.y = b.min[1] - h - EPS;
      if (s.vy > 0) s.vy = 0;
    }
  }
}

/**
 * Advance one movement step.
 * @param s move state (mutated)
 * @param cmd { buttons, yaw }
 * @param world CollisionWorld
 * @param p { speedMult, ads }
 */
export function stepMove(s, cmd, world, p, dt) {
  const b = cmd.buttons | 0;
  s.stepUp = 0;
  if (s.frozen) { s.vx = s.vz = 0; }
  if (s.slowT > 0) s.slowT = Math.max(0, s.slowT - dt);
  if (s.slideCd > 0) s.slideCd = Math.max(0, s.slideCd - dt);
  if (s.zipCd > 0) s.zipCd = Math.max(0, s.zipCd - dt);
  if (s.padCd > 0) s.padCd = Math.max(0, s.padCd - dt);
  const usePress = !!(b & BTN.INTERACT) && !s.useHeld;
  s.useHeld = !!(b & BTN.INTERACT);

  // --- zipline: grab with E near a cable, ride it, jump/crouch or reach the end to let go
  if (!s.zip && usePress && s.zipCd <= 0 && !s.grap && s.dashT <= 0 && !s.frozen && world.zips?.length) tryGrabZip(s, cmd, world);
  if (s.zip) { rideZip(s, b, world, dt); s.jumpHeld = !!(b & BTN.JUMP); return; }

  // --- wish direction
  let f = 0, r = 0;
  if (!s.frozen) {
    if (b & BTN.FWD) f += 1;
    if (b & BTN.BACK) f -= 1;
    if (b & BTN.RIGHT) r += 1;
    if (b & BTN.LEFT) r -= 1;
  }
  const sy = Math.sin(cmd.yaw), cy = Math.cos(cmd.yaw);
  let wx = -sy * f + cy * r;
  let wz = -cy * f - sy * r;
  const wl = Math.hypot(wx, wz);
  if (wl > 0) { wx /= wl; wz /= wl; }

  // --- crouch / slide
  const crouchDown = !!(b & BTN.CROUCH) && !s.frozen;
  const hspeed = Math.hypot(s.vx, s.vz);
  let speed = WALK_SPEED * (p.speedMult || 1);
  if (crouchDown && !s.crouchHeld && s.ground && s.slideCd <= 0 && hspeed > speed * 0.8) {
    s.slide = SLIDE_TIME;
    s.slideCd = 0.9;
    const boost = (speed * SLIDE_BOOST) / Math.max(hspeed, 0.001);
    s.vx *= boost; s.vz *= boost;
  }
  s.crouchHeld = crouchDown;
  if (crouchDown) s.crouch = true;
  else if (s.crouch) {
    // try to stand up
    if (world.free(s.x - s.hw, s.y + 0.05, s.z - s.hw, s.x + s.hw, s.y + s.sh, s.z + s.hw)) s.crouch = false;
  }
  if (!crouchDown) s.slide = 0;
  if (s.slide > 0) s.slide = Math.max(0, s.slide - dt);

  // sprint: hold forward + sprint; firing, aiming or crouching stops it. Kept while airborne.
  const wantSprint = !!(b & BTN.SPRINT) && !s.frozen && f > 0 && !p.ads && !(b & BTN.FIRE) && !s.crouch && s.slide <= 0;
  s.sprint = wantSprint && (s.ground || s.sprint);
  if (s.sprint) speed *= SPRINT_MULT;
  if (p.ads) speed *= ADS_SPEED_MULT;
  if (s.crouch && s.slide <= 0) speed *= CROUCH_SPEED_MULT;
  if (s.slowT > 0) speed *= 0.65;

  const h = playerHeight(s);

  // --- ladder
  const ladder = world.inLadder(s.x - s.hw - 0.05, s.y, s.z - s.hw - 0.05, s.x + s.hw + 0.05, s.y + h, s.z + s.hw + 0.05);
  s.onLadder = !!ladder && !s.grap && s.dashT <= 0;

  // --- special movement: dash & grapple override velocity
  if (s.dashT > 0) {
    s.dashT -= dt;
    s.vx = s.dashX * s.dashSpeed;
    s.vz = s.dashZ * s.dashSpeed;
    s.vy = 0;
    if (s.dashT <= 0) { s.vx *= 0.45; s.vz *= 0.45; }
  } else if (s.grap) {
    const dx = s.gx - s.x, dy = s.gy - (s.y + h * 0.5), dz = s.gz - s.z;
    const d = Math.hypot(dx, dy, dz);
    if (d < 1.4 || (b & BTN.JUMP && !s.jumpHeld)) {
      s.grap = false;
      if (b & BTN.JUMP) s.vy = Math.max(s.vy, JUMP_SPEED * 0.9);
    } else {
      const sp = s.grapSpeed || 22;
      s.vx = (dx / d) * sp; s.vy = (dy / d) * sp; s.vz = (dz / d) * sp;
    }
  } else if (s.onLadder) {
    s.vx = wx * speed * 0.5; s.vz = wz * speed * 0.5;
    s.vy = f > 0 ? LADDER_SPEED : f < 0 ? -LADDER_SPEED : 0;
    if (b & BTN.JUMP && !s.jumpHeld) { s.vy = JUMP_SPEED * 0.7; s.onLadder = false; }
  } else if (s.ground) {
    if (s.slide > 0) {
      const sp = Math.hypot(s.vx, s.vz);
      const ns = Math.max(0, sp - SLIDE_FRICTION * dt * Math.max(sp, 3));
      if (sp > 0) { s.vx *= ns / sp; s.vz *= ns / sp; }
      // a little steering
      s.vx += wx * 4 * dt; s.vz += wz * 4 * dt;
    } else {
      const accel = (s.gmat === 'ice' ? 9 : GROUND_ACCEL) * dt;
      const tx = wx * speed, tz = wz * speed;
      let ex = tx - s.vx, ez = tz - s.vz;
      const el = Math.hypot(ex, ez);
      if (el > accel) { ex *= accel / el; ez *= accel / el; }
      s.vx += ex; s.vz += ez;
    }
    if (b & BTN.JUMP && !s.frozen) {
      s.vy = JUMP_SPEED;
      s.ground = false;
      s.slide = 0;
    }
  } else {
    // air control (quake-ish)
    if (wl > 0) {
      const proj = s.vx * wx + s.vz * wz;
      const add = speed - proj;
      if (add > 0) {
        const a = Math.min(AIR_ACCEL * dt * speed, add);
        s.vx += wx * a; s.vz += wz * a;
      }
    }
  }
  s.jumpHeld = !!(b & BTN.JUMP);

  if (!s.onLadder && !(s.grap) && s.dashT <= 0) s.vy -= GRAVITY * dt;
  if (s.vy < -40) s.vy = -40;

  // --- integrate with substeps to avoid tunnelling
  const wasGround = s.ground;
  const mx = s.vx * dt, my = s.vy * dt, mz = s.vz * dt;
  const steps = Math.max(1, Math.ceil(Math.max(Math.abs(mx), Math.abs(my), Math.abs(mz)) / 0.2));
  s.ground = false;
  for (let i = 0; i < steps; i++) {
    const gBefore = wasGround || s.ground;
    s.ground = gBefore;
    const hitX = moveHorizontal(world, s, 0, mx / steps, h);
    const hitZ = moveHorizontal(world, s, 2, mz / steps, h);
    if ((hitX || hitZ) && s.grap) s.grap = false;
    s.ground = false;
    moveVertical(world, s, my / steps, h);
  }

  // jump pads: standing on one launches you
  if ((s.ground || wasGround) && s.padCd <= 0 && world.pads?.length && !s.frozen) {
    for (const pd of world.pads) {
      if (s.x > pd.min[0] && s.x < pd.max[0] && s.z > pd.min[2] && s.z < pd.max[2] && s.y > pd.min[1] && s.y < pd.max[1]) {
        s.vx = pd.v[0]; s.vy = pd.v[1]; s.vz = pd.v[2];
        s.ground = false; s.slide = 0; s.padCd = 0.4; s.padN = (s.padN + 1) % 1000;
        return;
      }
    }
  }

  // snap down small ledges/ramps when walking
  if (!s.ground && wasGround && s.vy <= 0 && s.dashT <= 0 && !s.grap) {
    const probe = world.query(s.x - s.hw, s.y - STEP_HEIGHT - 0.05, s.z - s.hw, s.x + s.hw, s.y, s.z + s.hw, tmp);
    let top = -Infinity, mat = '';
    for (const bx of probe) if (bx.max[1] <= s.y + EPS && bx.max[1] > top) { top = bx.max[1]; mat = bx.mat; }
    if (top > -Infinity) { s.stepUp -= s.y - top; s.y = top; s.ground = true; s.vy = 0; s.gmat = mat || ''; }
  }
}

function tryGrabZip(s, cmd, world) {
  const hx = s.x, hy = s.y + ZIP_HANG, hz = s.z;
  let best = -1, bd = ZIP_REACH, bt = 0;
  for (let i = 0; i < world.zips.length; i++) {
    const Z = world.zips[i];
    const dx = Z.b[0] - Z.a[0], dy = Z.b[1] - Z.a[1], dz = Z.b[2] - Z.a[2];
    const L2 = dx * dx + dy * dy + dz * dz;
    let t = ((hx - Z.a[0]) * dx + (hy - Z.a[1]) * dy + (hz - Z.a[2]) * dz) / L2;
    t = Math.max(0.01, Math.min(0.99, t));
    const d = Math.hypot(Z.a[0] + dx * t - hx, Z.a[1] + dy * t - hy, Z.a[2] + dz * t - hz);
    if (d < bd) { bd = d; best = i; bt = t; }
  }
  if (best < 0) return;
  const Z = world.zips[best];
  // ride the way you are looking (along the cable); near an end always ride away from it
  const lx = -Math.sin(cmd.yaw), lz = -Math.cos(cmd.yaw);
  const dot = (Z.b[0] - Z.a[0]) * lx + (Z.b[2] - Z.a[2]) * lz;
  let dir = dot >= 0 ? 1 : -1;
  if (bt < 0.06) dir = 1; else if (bt > 0.94) dir = -1;
  s.zip = best + 1; s.zt = bt; s.zdir = dir;
  s.onLadder = false; s.slide = 0; s.crouch = false;
}

function rideZip(s, b, world, dt) {
  const Z = world.zips[s.zip - 1];
  const dx = (Z.b[0] - Z.a[0]) / Z.len, dy = (Z.b[1] - Z.a[1]) / Z.len, dz = (Z.b[2] - Z.a[2]) / Z.len;
  const ty = dy * s.zdir; // > 0 when riding uphill
  const speed = ZIP_SPEED * (1 - ty * 0.6);
  s.zt += (s.zdir * speed * dt) / Z.len;
  const jumpPress = !!(b & BTN.JUMP) && !s.jumpHeld;
  let off = jumpPress || !!(b & BTN.CROUCH) || s.frozen || s.zt <= 0 || s.zt >= 1;
  const t = Math.max(0, Math.min(1, s.zt));
  const nx = Z.a[0] + dx * Z.len * t, ny = Z.a[1] + dy * Z.len * t - ZIP_HANG, nz = Z.a[2] + dz * Z.len * t;
  if (!off && !world.free(nx - s.hw, ny + 0.05, nz - s.hw, nx + s.hw, ny + s.sh, nz + s.hw)) off = true;
  s.vx = dx * s.zdir * speed; s.vy = dy * s.zdir * speed; s.vz = dz * s.zdir * speed;
  if (off) {
    s.zip = 0; s.zipCd = 0.4;
    s.vx *= 0.75; s.vz *= 0.75;
    s.vy = jumpPress ? JUMP_SPEED * 0.85 : Math.min(s.vy, 2);
    return;
  }
  s.x = nx; s.y = ny; s.z = nz;
  s.ground = false;
}

/** Utility: eye position of a move state. */
export function eyePos(s, out = { x: 0, y: 0, z: 0 }) {
  out.x = s.x; out.y = s.y + eyeHeight(s); out.z = s.z;
  return out;
}
