// Walkable navigation graph over a map's static collision world.
// Each grid column (0.4 m) can hold several standable levels (floor, roof, bridge...).
// Edges: walk/step to neighbours, short jumps up (<= 1.15 m), any drop, 2-cell hops over gaps,
// and ladders (connect every level along the ladder). Used by the bots and the map tests.
import { loadMap } from '../../shared/maps/index.js';

const CELL = 0.4;
const HW = 0.24; // a bit narrower than the real player to tolerate grid quantisation
const BODY = 1.7;
const MAX_UP = 1.15; // jump apex is ~1.23 m
const STEP = 0.4; // movement auto-steps up 0.45 m, so the body check starts above that
export const JUMP_UP = 0.42; // rises above this need a jump

export function buildNav(data, world) {
  let x0 = Infinity, x1 = -Infinity, z0 = Infinity, z1 = -Infinity;
  for (const b of data.boxes) {
    if (b.mat === 'invis') continue;
    x0 = Math.min(x0, b.min[0]); x1 = Math.max(x1, b.max[0]);
    z0 = Math.min(z0, b.min[2]); z1 = Math.max(z1, b.max[2]);
  }
  x0 = Math.max(x0, -80); x1 = Math.min(x1, 80); z0 = Math.max(z0, -80); z1 = Math.min(z1, 80);
  const nx = Math.ceil((x1 - x0) / CELL), nz = Math.ceil((z1 - z0) / CELL);
  const inKill = (x, y, z) => data.killZones.some((k) => x > k.min[0] && x < k.max[0] && y > k.min[1] && y < k.max[1] && z > k.min[2] && z < k.max[2])
    || (data.water || []).some((w) => x > w.x0 && x < w.x1 && z > w.z0 && z < w.z1 && y < w.y + 0.3);
  const cols = new Array(nx * nz);
  const nodes = [];
  for (let i = 0; i < nx; i++) {
    for (let j = 0; j < nz; j++) {
      const x = x0 + (i + 0.5) * CELL, z = z0 + (j + 0.5) * CELL;
      const levels = [];
      let top = 40;
      for (let k = 0; k < 12; k++) {
        const h = world.raycast(x, top, z, 0, -1, 0, top + 10);
        if (!h) break;
        const y = top - h.t;
        if (world.free(x - HW, y + STEP, z - HW, x + HW, y + BODY, z + HW) && !inKill(x, y + 0.1, z)) {
          const n = { i, j, x, y, z, id: nodes.length };
          nodes.push(n);
          levels.push(n);
        }
        top = h.box.min[1] - 0.01;
        if (top < -6) break;
      }
      cols[i * nz + j] = levels;
    }
  }
  const col = (i, j) => (i < 0 || j < 0 || i >= nx || j >= nz ? [] : cols[i * nz + j]);

  const ladders = data.ladders || [];
  const pads = data.pads || [];
  const padOf = (n) => pads.find((p) => n.x > p.min[0] && n.x < p.max[0] && n.z > p.min[2] && n.z < p.max[2] && n.y > p.min[1] && n.y < p.max[1]);
  const nearLadder = (n, l) => n.x > l.min[0] - 0.7 && n.x < l.max[0] + 0.7 && n.z > l.min[2] - 0.7 && n.z < l.max[2] + 0.7;
  const neighbours = (n) => {
    const out = [];
    // standing on a jump pad always launches you: its only edge is to where it lands
    const pad = padOf(n);
    if (pad) {
      const land = pad.to ? nodeAt({ x: pad.to[0], y: pad.to[1], z: pad.to[2] }, 0.8, 1.5) : null;
      if (land) out.push(land);
      return out;
    }
    // 1-cell steps plus 2-cell hops (a player is wider than a cell and can jump small gaps)
    for (const [di, dj] of [[1, 0], [-1, 0], [0, 1], [0, -1], [2, 0], [-2, 0], [0, 2], [0, -2]]) {
      for (const m of col(n.i + di, n.j + dj)) {
        if (m.y - n.y > MAX_UP) continue;
        const hy = Math.max(n.y, m.y);
        const mx = (n.x + m.x) / 2, mz = (n.z + m.z) / 2;
        if (world.free(mx - HW, hy + STEP, mz - HW, mx + HW, hy + BODY, mz + HW)) out.push(m);
      }
    }
    for (const l of ladders) {
      if (nearLadder(n, l) && n.y > l.min[1] - 0.6 && n.y < l.max[1] + 0.6) {
        for (let i = Math.floor((l.min[0] - 0.7 - x0) / CELL); i <= Math.ceil((l.max[0] + 0.7 - x0) / CELL); i++) {
          for (let j = Math.floor((l.min[2] - 0.7 - z0) / CELL); j <= Math.ceil((l.max[2] + 0.7 - z0) / CELL); j++) {
            for (const m of col(i, j)) if (m !== n && m.y > l.min[1] - 0.6 && m.y < l.max[1] + 1.2) out.push(m);
          }
        }
      }
    }
    return out;
  };
  const nodeAt = (p, tolUp = 0.6, tolDown = 1.3) => {
    const i = Math.floor((p.x - x0) / CELL), j = Math.floor((p.z - z0) / CELL);
    let best = null;
    for (let di = -1; di <= 1; di++) for (let dj = -1; dj <= 1; dj++) {
      for (const n of col(i + di, j + dj)) {
        const d = Math.abs(n.y - p.y) + Math.hypot(n.x - p.x, n.z - p.z) * 0.5;
        if (n.y < p.y + tolUp && n.y > p.y - tolDown && (!best || d < best.d)) best = { n, d };
      }
    }
    return best ? best.n : null;
  };
  /** Like nodeAt but widens the search (bots can stand on edges between columns). */
  const nearest = (p, radius = 4) => {
    const direct = nodeAt(p);
    if (direct) return direct;
    const i0 = Math.floor((p.x - x0) / CELL), j0 = Math.floor((p.z - z0) / CELL);
    let best = null;
    for (let r = 2; r <= radius; r++) {
      for (let di = -r; di <= r; di++) for (let dj = -r; dj <= r; dj++) {
        if (Math.abs(di) !== r && Math.abs(dj) !== r) continue;
        for (const n of col(i0 + di, j0 + dj)) {
          if (n.y > p.y + 1.2 || n.y < p.y - 3) continue;
          const d = Math.hypot(n.x - p.x, (n.y - p.y) * 2, n.z - p.z);
          if (!best || d < best.d) best = { n, d };
        }
      }
      if (best) return best.n;
    }
    return null;
  };
  const flood = (start) => {
    const seen = new Uint8Array(nodes.length);
    if (!start) return seen;
    const q = [start];
    seen[start.id] = 1;
    while (q.length) {
      const n = q.pop();
      for (const m of neighbours(n)) if (!seen[m.id]) { seen[m.id] = 1; q.push(m); }
    }
    return seen;
  };
  const isLadderEdge = (a, b) => ladders.some((l) => nearLadder(a, l) && nearLadder(b, l) && Math.abs(a.y - b.y) > MAX_UP * 0.9);
  return { nodeAt, nearest, flood, nodes, neighbours, isLadderEdge, cell: CELL };
}

// ---------------------------------------------------------------- bot navigation (cached per map)
const cache = new Map();

/** Navigation graph with precomputed adjacency and A* search. */
export function navFor(mapId) {
  if (cache.has(mapId)) return cache.get(mapId);
  const { data, world } = loadMap(mapId);
  const g = buildNav(data, world);
  const N = g.nodes.length;
  // CSR adjacency
  const start = new Int32Array(N + 1);
  const lists = g.nodes.map((n) => g.neighbours(n).map((m) => m.id));
  let total = 0;
  for (let i = 0; i < N; i++) { start[i] = total; total += lists[i].length; }
  start[N] = total;
  const adj = new Int32Array(total);
  for (let i = 0; i < N; i++) adj.set(lists[i], start[i]);
  // the main connected region (spawns live there); used for random roaming goals
  const firstSpawn = Object.values(data.spawns).flat()[0];
  const main = g.flood(firstSpawn ? g.nodeAt(firstSpawn) : g.nodes[0]);
  const mainList = [];
  for (let i = 0; i < N; i++) if (main[i]) mainList.push(i);

  const gScore = new Float32Array(N);
  const came = new Int32Array(N);
  const stamp = new Uint32Array(N);
  const closed = new Uint32Array(N);
  let run = 0;

  const nav = {
    ...g,
    adj, start,
    mainList,
    inMain: (n) => !!main[n.id],
    randomNode(filter) {
      for (let k = 0; k < 40; k++) {
        const n = g.nodes[mainList[(Math.random() * mainList.length) | 0]];
        if (!filter || filter(n)) return n;
      }
      return g.nodes[mainList[(Math.random() * mainList.length) | 0]];
    },
    /** A* from node a to node b. Returns an array of nodes (a excluded) or null. */
    path(a, b, maxExpand = 9000) {
      if (!a || !b) return null;
      if (a === b) return [b];
      run++;
      const heap = new MinHeap();
      // slightly inflated heuristic: much faster, paths stay near-optimal for bot purposes
      const h = (n) => Math.hypot(n.x - b.x, (n.y - b.y) * 1.5, n.z - b.z) * 1.3;
      stamp[a.id] = run; gScore[a.id] = 0; came[a.id] = -1;
      heap.push(a.id, h(a));
      let expanded = 0;
      while (heap.size) {
        const cur = heap.pop();
        if (closed[cur] === run) continue;
        closed[cur] = run;
        if (cur === b.id) {
          const out = [];
          for (let c = cur; c !== -1 && c !== a.id; c = came[c]) out.push(g.nodes[c]);
          return out.reverse();
        }
        if (++expanded > maxExpand) return null;
        const cn = g.nodes[cur];
        for (let k = start[cur]; k < start[cur + 1]; k++) {
          const nb = adj[k];
          if (closed[nb] === run) continue;
          const nn = g.nodes[nb];
          const dy = nn.y - cn.y;
          // climbing costs a little more (jumps / ladders are slower than walking)
          const cost = Math.hypot(nn.x - cn.x, nn.z - cn.z) + (dy > JUMP_UP ? 0.8 + dy : Math.abs(dy) * 0.3);
          const ng = gScore[cur] + cost;
          if (stamp[nb] !== run || ng < gScore[nb]) {
            stamp[nb] = run; gScore[nb] = ng; came[nb] = cur;
            heap.push(nb, ng + h(nn));
          }
        }
      }
      return null;
    },
  };
  cache.set(mapId, nav);
  return nav;
}

class MinHeap {
  constructor() { this.ids = []; this.keys = []; }
  get size() { return this.ids.length; }
  push(id, key) {
    const ids = this.ids, keys = this.keys;
    let i = ids.length;
    ids.push(id); keys.push(key);
    while (i > 0) {
      const p = (i - 1) >> 1;
      if (keys[p] <= key) break;
      ids[i] = ids[p]; keys[i] = keys[p];
      i = p;
    }
    ids[i] = id; keys[i] = key;
  }
  pop() {
    const ids = this.ids, keys = this.keys;
    const top = ids[0];
    const lastId = ids.pop(), lastKey = keys.pop();
    if (ids.length) {
      let i = 0;
      const n = ids.length;
      for (;;) {
        let c = 2 * i + 1;
        if (c >= n) break;
        if (c + 1 < n && keys[c + 1] < keys[c]) c++;
        if (keys[c] >= lastKey) break;
        ids[i] = ids[c]; keys[i] = keys[c];
        i = c;
      }
      ids[i] = lastId; keys[i] = lastKey;
    }
    return top;
  }
}
