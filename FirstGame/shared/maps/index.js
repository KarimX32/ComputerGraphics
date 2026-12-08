import { buildDusthaven } from './dusthaven.js';
import { buildHarborline } from './harborline.js';
import { buildFrostpeak } from './frostpeak.js';
import { buildRange } from './range.js';
import { buildManor } from './manor.js';
import { CollisionWorld } from '../physics/world.js';

const BUILDERS = {
  dusthaven: buildDusthaven,
  harborline: buildHarborline,
  frostpeak: buildFrostpeak,
  range: buildRange,
  manor: buildManor,
};

export const MAP_INFO = {
  dusthaven: { name: 'Dusthaven', blurb: 'Desert village — rooftops, bazaar and a sniper alley', color: '#e0a458' },
  harborline: { name: 'Harborline', blurb: 'Sunset dockyard — container maze, cranes and piers', color: '#f97362' },
  frostpeak: { name: 'Frostpeak', blurb: 'Snowy outpost — hills, bunker tunnels, frozen pond', color: '#93c5fd' },
  range: { name: 'The Range', blurb: 'Neon shooting hall', color: '#ec4899' },
  manor: { name: 'Hollow Manor', blurb: 'Dark mansion & hedge maze', color: '#7c3aed' },
};

export const MAP_IDS = Object.keys(BUILDERS);

const cache = new Map();

/** Builds (and caches) map data + its collision world. */
export function loadMap(id) {
  if (cache.has(id)) return cache.get(id);
  const data = BUILDERS[id]();
  const world = new CollisionWorld(data.boxes.filter((b) => b.solid), data.ladders, data);
  const out = { data, world };
  cache.set(id, out);
  return out;
}

/** Fresh collision world (servers need their own because dynamic boxes are per-match). */
export function freshWorld(id) {
  const { data } = loadMap(id);
  return new CollisionWorld(data.boxes.filter((b) => b.solid).map((b) => ({ ...b })), data.ladders, data);
}
