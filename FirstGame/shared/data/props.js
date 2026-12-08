// Prop catalogue: every disguisable decor object. Size is the collision box (w, h, d) in metres.
// The client's PropFactory builds the matching low-poly mesh for each type.

export const PROPS = {
  crate: { name: 'Crate', size: [1.0, 1.0, 1.0] },
  barrel: { name: 'Barrel', size: [0.75, 1.1, 0.75] },
  pallet: { name: 'Pallet', size: [1.2, 0.18, 1.0] },
  chair: { name: 'Chair', size: [0.55, 1.0, 0.55] },
  table: { name: 'Table', size: [1.6, 0.8, 0.9] },
  cone: { name: 'Traffic Cone', size: [0.45, 0.7, 0.45] },
  tires: { name: 'Tire Stack', size: [0.9, 0.9, 0.9] },
  bin: { name: 'Trash Bin', size: [0.7, 1.05, 0.7] },
  lamppost: { name: 'Lamp Post', size: [0.3, 3.6, 0.3] },
  plant: { name: 'Potted Plant', size: [0.6, 1.2, 0.6] },
  bench: { name: 'Bench', size: [1.8, 0.85, 0.6] },
  mailbox: { name: 'Mailbox', size: [0.5, 1.2, 0.5] },
  hydrant: { name: 'Hydrant', size: [0.45, 0.8, 0.45] },
  sandbags: { name: 'Sandbags', size: [1.8, 0.8, 0.7] },
  boxes: { name: 'Box Stack', size: [0.8, 1.3, 0.8] },
  tv: { name: 'TV', size: [0.9, 0.65, 0.35] },
  wardrobe: { name: 'Wardrobe', size: [1.3, 2.1, 0.65] },
  bookshelf: { name: 'Bookshelf', size: [1.4, 2.0, 0.4] },
  bed: { name: 'Bed', size: [1.5, 0.6, 2.1] },
  clock: { name: 'Grandfather Clock', size: [0.6, 2.0, 0.45] },
  vase: { name: 'Vase', size: [0.45, 0.8, 0.45] },
  snowman: { name: 'Snowman', size: [0.9, 1.6, 0.9] },
  buoy: { name: 'Buoy', size: [0.9, 1.3, 0.9] },
  lifebuoy: { name: 'Life Ring', size: [0.8, 0.8, 0.2] },
  basket: { name: 'Market Basket', size: [0.7, 0.5, 0.7] },
  sofa: { name: 'Sofa', size: [2.0, 0.85, 0.9] },
  lamp: { name: 'Floor Lamp', size: [0.45, 1.6, 0.45] },
};

export const PROP_TYPES = Object.keys(PROPS);

/** Collision box of a placed prop (rotation snapped to 90° steps for the AABB). */
export function propBox(p) {
  const def = PROPS[p.type];
  const s = p.scale || 1;
  let [w, h, d] = def.size;
  const q = Math.round(((p.rot || 0) / (Math.PI / 2))) & 1;
  if (q) [w, d] = [d, w];
  return { min: [p.x - (w * s) / 2, p.y, p.z - (d * s) / 2], max: [p.x + (w * s) / 2, p.y + h * s, p.z + (d * s) / 2] };
}
