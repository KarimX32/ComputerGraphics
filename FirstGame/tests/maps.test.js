// Map sanity: every spawn and coin point must be standable and reachable on foot from the
// first spawn (flood fill over a walkable grid with jumps, drops and ladders).
import { describe, it, expect } from 'vitest';
import { loadMap, MAP_IDS } from '../shared/maps/index.js';
import { rangeWallPoint, BOOTH_X } from '../shared/maps/range.js';
import { TargetRange } from '../server/modes/TargetRange.js';

import { buildNav } from './nav.js';
import { createMoveState, stepMove } from '../shared/physics/movement.js';
import { BTN, ZIP_HANG } from '../shared/constants.js';

const NOP = { speedMult: 1, ads: false };

describe.each(MAP_IDS)('map %s', (id) => {
  const { data, world } = loadMap(id);
  const nav = buildNav(data, world);
  const spawns = Object.entries(data.spawns).flatMap(([team, list]) => list.map((s, k) => ({ ...s, label: `${team}#${k}` })));
  const coins = data.coinPoints.map((c, k) => ({ ...c, label: `coin#${k}` }));

  it('has spawns', () => {
    expect(spawns.length).toBeGreaterThan(0);
  });

  it('every spawn and coin point is standable', () => {
    const bad = [...spawns, ...coins].filter((p) => !nav.nodeAt(p)).map((p) => p.label);
    expect(bad).toEqual([]);
  });

  // the range is six sealed booths by design
  if (id !== 'range') {
    it('every spawn and coin point is reachable from the first spawn', () => {
      const all = [...spawns, ...coins];
      const seen = nav.flood(nav.nodeAt(all[0]));
      const bad = all.filter((p) => { const n = nav.nodeAt(p); return !n || !seen[n.id]; }).map((p) => `${p.label} (${p.x},${p.y},${p.z})`);
      expect(bad).toEqual([]);
    });
  }

  it('every jump pad lands on its target', () => {
    const bad = [];
    for (const pd of data.pads || []) {
      if (!pd.to) continue;
      const st = createMoveState(pd.x, pd.y + 0.01, pd.z);
      st.ground = true;
      let landed = false;
      for (let i = 0; i < 400 && !landed; i++) {
        stepMove(st, { buttons: 0, yaw: 0, pitch: 0 }, world, NOP, 1 / 60);
        if (i > 10 && st.ground) landed = true;
      }
      const miss = Math.hypot(st.x - pd.to[0], st.z - pd.to[2]);
      if (!landed || miss > 1.6 || Math.abs(st.y - pd.to[1]) > 0.5) bad.push(`pad (${pd.x},${pd.y},${pd.z}) landed at (${st.x.toFixed(1)},${st.y.toFixed(1)},${st.z.toFixed(1)})`);
    }
    expect(bad).toEqual([]);
  });

  it('every zipline can be ridden end to end both ways', () => {
    const bad = [];
    for (const Z of data.zips || []) {
      for (const [from, to] of [[Z.a, Z.b], [Z.b, Z.a]]) {
        // stand under the start anchor, look toward the other end, press E
        const st = createMoveState(from[0] + (to[0] - from[0]) * 0.03, from[1] - ZIP_HANG - 0.5, from[2] + (to[2] - from[2]) * 0.03);
        for (let i = 0; i < 30; i++) stepMove(st, { buttons: 0, yaw: 0, pitch: 0 }, world, NOP, 1 / 60); // settle onto the floor
        const yaw = Math.atan2(-(to[0] - from[0]), -(to[2] - from[2]));
        stepMove(st, { buttons: BTN.INTERACT, yaw, pitch: 0 }, world, NOP, 1 / 60);
        if (!st.zip) { bad.push(`zip from (${from}) could not be grabbed (stood at y ${st.y.toFixed(2)})`); continue; }
        let t = 0;
        for (let i = 0; i < 1200 && st.zip; i++) { stepMove(st, { buttons: BTN.INTERACT, yaw, pitch: 0 }, world, NOP, 1 / 60); if (st.zip) t = st.zt; }
        const end = Math.hypot(st.x - to[0], st.z - to[2]);
        if (end > 2) bad.push(`zip from (${from}) dropped off at t=${t.toFixed(2)} (${st.x.toFixed(1)},${st.y.toFixed(1)},${st.z.toFixed(1)})`);
      }
    }
    expect(bad).toEqual([]);
  });
});

describe('Target Range line of fire', () => {
  it('every booth can hit every part of the LED wall', () => {
    const { world } = loadMap('range');
    const filter = (b) => b.mat !== 'invis';
    let fails = 0;
    for (const bx of BOOTH_X) {
      for (const ez of [8.9, 11, 13.1]) {
        for (let u = 0.05; u <= 0.95; u += 0.05) {
          for (let v = 0.08; v <= 0.92; v += 0.12) {
            const p = rangeWallPoint(u, v);
            const e = { kind: 'target', state: 0, ...p, shape: 1, size: 0.5 };
            const mode = Object.create(TargetRange.prototype);
            mode.match = { ents: new Map([[1, e]]) };
            const o = { x: bx, y: 2.65, z: ez };
            const dx = p.x - o.x, dy = p.y - o.y, dz = p.z - o.z, L = Math.hypot(dx, dy, dz);
            const d = { x: dx / L, y: dy / L, z: dz / L };
            const wh = world.raycast(o.x, o.y, o.z, d.x, d.y, d.z, 200, filter);
            if (!mode.rayTargets(o, d, wh ? wh.t : 200)) fails++;
          }
        }
      }
    }
    expect(fails).toBe(0);
  });
});
