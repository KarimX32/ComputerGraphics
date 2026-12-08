import { describe, it, expect } from 'vitest';
import { CollisionWorld } from '../shared/physics/world.js';
import { createMoveState, copyMoveState, stepMove } from '../shared/physics/movement.js';
import { loadMap } from '../shared/maps/index.js';
import { BTN, TICK_RATE } from '../shared/constants.js';

describe('raycast', () => {
  const world = new CollisionWorld([
    { min: [-1, 0, 4], max: [1, 2, 5], mat: 'concrete', solid: true },
    { min: [-1, 0, 8], max: [1, 2, 9], mat: 'invis', solid: true },
  ]);

  it('hits the near face with the right distance and normal', () => {
    const h = world.raycast(0, 1, 0, 0, 0, 1, 100);
    expect(h.t).toBeCloseTo(4, 5);
    expect([h.nx, h.ny, h.nz]).toEqual([0, 0, -1]);
  });
  it('respects maxT and filters', () => {
    expect(world.raycast(0, 1, 0, 0, 0, 1, 3.9)).toBeNull();
    const h = world.raycast(0, 1, 6, 0, 0, 1, 100);
    expect(h.box.mat).toBe('invis');
    expect(world.raycast(0, 1, 6, 0, 0, 1, 100, (b) => b.mat !== 'invis')).toBeNull();
  });
  it('misses when passing over a box', () => {
    expect(world.raycast(0, 2.5, 0, 0, 0, 1, 100)).toBeNull();
  });
  it('handles diagonal rays across grid cells', () => {
    const w = new CollisionWorld([{ min: [30, 0, 30], max: [31, 3, 31], mat: 'x', solid: true }]);
    const d = Math.SQRT1_2;
    const h = w.raycast(0, 1, 0, d, 0, d, 200);
    expect(h).not.toBeNull();
    expect(h.t).toBeCloseTo(30 / d, 4);
  });
  it('los is symmetric', () => {
    const a = { x: 0, y: 1, z: 0 }, b = { x: 0, y: 1, z: 6 }, c = { x: 3, y: 1, z: 6 };
    expect(world.los(a, b)).toBe(false);
    expect(world.los(b, a)).toBe(false);
    expect(world.los(a, c)).toBe(world.los(c, a));
  });
});

describe('movement determinism (client prediction == server)', () => {
  const { data, world } = loadMap('dusthaven');
  const sp = data.spawns.A[0];
  const dt = 1 / TICK_RATE;
  const script = (i) => {
    let b = 0;
    if (i % 200 < 150) b |= BTN.FWD;
    if (i % 90 > 60) b |= BTN.LEFT;
    if (i % 120 === 30) b |= BTN.JUMP;
    if (i % 300 > 250) b |= BTN.CROUCH;
    return { buttons: b, yaw: Math.sin(i / 70) * 2 };
  };
  const run = (s, from, to) => {
    for (let i = from; i < to; i++) stepMove(s, script(i), world, { speedMult: 1, ads: false }, dt);
    return s;
  };

  it('same inputs give the exact same state', () => {
    const a = run(createMoveState(sp.x, sp.y, sp.z), 0, 900);
    const b = run(createMoveState(sp.x, sp.y, sp.z), 0, 900);
    expect(a).toEqual(b);
    // it actually moved somewhere
    expect(Math.hypot(a.x - sp.x, a.z - sp.z)).toBeGreaterThan(2);
  });

  it('reconciling from a mid-run snapshot and replaying lands on the same state', () => {
    const full = run(createMoveState(sp.x, sp.y, sp.z), 0, 900);
    const half = run(createMoveState(sp.x, sp.y, sp.z), 0, 450);
    const snap = copyMoveState({}, JSON.parse(JSON.stringify(half))); // through the wire
    const replay = run(snap, 450, 900);
    expect(replay.x).toBe(full.x);
    expect(replay.y).toBe(full.y);
    expect(replay.z).toBe(full.z);
  });

  it('stays on the ground standing still', () => {
    const s = run(createMoveState(sp.x, sp.y + 0.5, sp.z), 0, 0);
    for (let i = 0; i < 120; i++) stepMove(s, { buttons: 0, yaw: 0 }, world, { speedMult: 1, ads: false }, dt);
    expect(s.ground).toBe(true);
    expect(Math.abs(s.y - sp.y)).toBeLessThan(0.6);
  });
});
