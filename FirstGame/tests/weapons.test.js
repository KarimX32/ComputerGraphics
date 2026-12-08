import { describe, it, expect } from 'vitest';
import { createWeaponState, stepWeapon } from '../shared/sim/weapons.js';
import { WEAPONS } from '../shared/data/weapons.js';
import { BTN, TICK_RATE } from '../shared/constants.js';

const DT = 1 / TICK_RATE;

/** Runs a weapon for `secs` with `buttons(t)` held; returns all events. */
function run(ws, secs, buttons, start = 0) {
  const events = [];
  let prev = 0, shots = 0;
  const n = Math.round(secs * TICK_RATE);
  for (let i = 0; i < n; i++) {
    const time = start + i * DT;
    const b = buttons(time);
    shots += stepWeapon(ws, { time, dt: DT, buttons: b, prevButtons: prev, playerId: 1, shotCount: shots, events, canFire: true });
    prev = b;
  }
  return events;
}

describe('auto reload', () => {
  it('an emptied rifle reloads by itself and comes back full', () => {
    const ws = createWeaponState('striker');
    const w = WEAPONS.striker;
    // hold fire for 4 s: 30 rounds at 600 rpm take 3 s, then it should reload on its own
    const ev = run(ws, 3.3, () => BTN.FIRE);
    expect(ev.filter((e) => e.type === 'shot').length).toBe(w.mag);
    const rl = ev.filter((e) => e.type === 'reload');
    expect(rl.length).toBe(1);
    expect(rl[0].auto).toBe(1);
    expect(rl[0].e).toBe(1);
    run(ws, w.reload + 0.1, () => 0, 3.3);
    expect(ws.ammo).toBe(w.mag);
    expect(ws.reserve).toBe(w.reserve - w.mag);
  });

  it('works for every gun with a magazine, including shell-by-shell and bolt guns', () => {
    for (const w of Object.values(WEAPONS)) {
      if (!(w.mag > 0) || w.infinite) continue;
      const ws = createWeaponState(w.id);
      ws.ammo = 1;
      // hold the trigger until the last round goes (the LMG spins up first)
      const ev = run(ws, 0.3, () => (ws.ammo > 0 ? BTN.FIRE : 0));
      expect(ev.some((e) => e.type === 'shot'), w.id).toBe(true);
      const ev2 = ev.concat(run(ws, 60 / w.rpm + 0.3, () => 0, 0.3));
      expect(ev2.some((e) => e.type === 'reload'), w.id).toBe(true);
      run(ws, w.reload * (w.reloadPerShell ? w.mag : 1) + 0.5, () => 0, 2);
      expect(ws.ammo, w.id).toBe(w.mag);
    }
  });

  it('does not reload a magazine that still has rounds', () => {
    const ws = createWeaponState('striker');
    ws.ammo = 3;
    const ev = run(ws, 1, () => 0);
    expect(ev.length).toBe(0);
    expect(ws.reloadT).toBe(0);
  });

  it('waits for the gun to be ready (no reload while it cannot fire)', () => {
    const ws = createWeaponState('pip');
    ws.ammo = 0;
    const events = [];
    stepWeapon(ws, { time: 0, dt: DT, buttons: 0, prevButtons: 0, playerId: 1, shotCount: 0, events, canFire: false });
    expect(events.length).toBe(0);
    stepWeapon(ws, { time: DT, dt: DT, buttons: 0, prevButtons: 0, playerId: 1, shotCount: 0, events, canFire: true });
    expect(events[0]?.type).toBe('reload');
  });

  it('a manual reload with rounds left is flagged as not empty', () => {
    const ws = createWeaponState('striker');
    ws.ammo = 10;
    const ev = run(ws, 0.1, (t) => (t < 0.02 ? BTN.RELOAD : 0));
    expect(ev[0]).toMatchObject({ type: 'reload', e: 0 });
  });
});
