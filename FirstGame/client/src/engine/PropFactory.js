// Low-poly prop models. Every prop is one merged vertex-coloured geometry (cached per type).
import * as GL from '../gl/index.js';
import { Kit, vcMaterial } from './modelkit.js';
import { PROPS } from '../../../shared/data/props.js';

const cache = new Map();

const BUILDERS = {
  crate: (k) => {
    k.boxB(1, 1, 1, 0, 0, 0, 0xa0703c);
    for (const s of [-1, 1]) {
      k.box(1.02, 0.1, 0.1, 0, 0.05, s * 0.46, 0x6b4423); k.box(1.02, 0.1, 0.1, 0, 0.95, s * 0.46, 0x6b4423);
      k.box(0.1, 0.1, 1.02, s * 0.46, 0.05, 0, 0x6b4423); k.box(0.1, 0.1, 1.02, s * 0.46, 0.95, 0, 0x6b4423);
    }
    k.box(1.02, 0.1, 0.1, 0, 0.5, 0.46, 0x6b4423, 0, 0, 0.78);
  },
  barrel: (k) => {
    k.cyl(0.36, 0.36, 1.1, 0, 0.55, 0, 0x2563eb, 12);
    k.cyl(0.375, 0.375, 0.06, 0, 0.25, 0, 0x1e3a8a, 12);
    k.cyl(0.375, 0.375, 0.06, 0, 0.85, 0, 0x1e3a8a, 12);
    k.cyl(0.3, 0.3, 0.02, 0, 1.105, 0, 0x93c5fd, 12);
  },
  pallet: (k) => {
    for (let i = 0; i < 5; i++) k.box(1.2, 0.04, 0.16, 0, 0.16, -0.42 + i * 0.21, 0xc0915a);
    for (const x of [-0.5, 0, 0.5]) k.boxB(0.12, 0.12, 1.0, x, 0, 0, 0x9c6f3e);
  },
  chair: (k) => {
    k.boxB(0.5, 0.06, 0.5, 0, 0.45, 0, 0x8b5a2b);
    for (const [x, z] of [[-0.21, -0.21], [0.21, -0.21], [-0.21, 0.21], [0.21, 0.21]]) k.boxB(0.05, 0.45, 0.05, x, 0, z, 0x6b4423);
    k.boxB(0.5, 0.5, 0.05, 0, 0.5, -0.23, 0x8b5a2b);
  },
  table: (k) => {
    k.boxB(1.6, 0.08, 0.9, 0, 0.72, 0, 0x9a6b3d);
    for (const [x, z] of [[-0.7, -0.35], [0.7, -0.35], [-0.7, 0.35], [0.7, 0.35]]) k.boxB(0.08, 0.72, 0.08, x, 0, z, 0x6b4423);
  },
  cone: (k) => {
    k.boxB(0.45, 0.04, 0.45, 0, 0, 0, 0xea580c);
    k.cone(0.19, 0.66, 0, 0.37, 0, 0xf97316, 10);
    k.cyl(0.125, 0.155, 0.12, 0, 0.36, 0, 0xffffff, 10);
  },
  tires: (k) => {
    for (let i = 0; i < 3; i++) k.torus(0.32, 0.13, 0, 0.14 + i * 0.28, 0, 0x1f2937, Math.PI / 2, 0, 0, 14);
  },
  bin: (k) => {
    k.cyl(0.32, 0.28, 0.95, 0, 0.475, 0, 0x4b5563, 12);
    k.cyl(0.36, 0.36, 0.1, 0, 1.0, 0, 0x374151, 12);
    k.box(0.2, 0.04, 0.06, 0, 1.07, 0, 0x111827);
  },
  lamppost: (k) => {
    k.cyl(0.08, 0.11, 3.3, 0, 1.65, 0, 0x1f2937, 8);
    k.box(0.5, 0.08, 0.08, 0.2, 3.3, 0, 0x1f2937);
    k.box(0.34, 0.2, 0.3, 0.4, 3.2, 0, 0x111827);
    k.box(0.28, 0.04, 0.24, 0.4, 3.09, 0, 0xfff1a8);
    k.cyl(0.18, 0.2, 0.15, 0, 0.075, 0, 0x111827, 8);
  },
  plant: (k) => {
    k.cyl(0.24, 0.18, 0.45, 0, 0.225, 0, 0xb45309, 10);
    k.sphere(0.32, 0, 0.75, 0, 0x2f7d32, 8, 6);
    k.sphere(0.22, 0.12, 0.98, 0.05, 0x3f9d42, 8, 6);
    k.sphere(0.2, -0.12, 0.92, -0.08, 0x2a6b2c, 8, 6);
  },
  bench: (k) => {
    for (let i = 0; i < 3; i++) k.box(1.8, 0.05, 0.14, 0, 0.45, -0.18 + i * 0.17, 0x9a6b3d);
    for (let i = 0; i < 2; i++) k.box(1.8, 0.12, 0.04, 0, 0.62 + i * 0.16, 0.27, 0x9a6b3d);
    for (const x of [-0.75, 0.75]) { k.boxB(0.06, 0.45, 0.5, x, 0, 0, 0x1f2937); k.boxB(0.06, 0.4, 0.05, x, 0.45, 0.27, 0x1f2937); }
  },
  mailbox: (k) => {
    k.boxB(0.08, 0.8, 0.08, 0, 0, 0, 0x374151);
    k.boxB(0.36, 0.3, 0.5, 0, 0.8, 0, 0x1d4ed8);
    k.cyl(0.18, 0.18, 0.5, 0, 1.1, 0, 0x1d4ed8, 10, Math.PI / 2);
    k.box(0.04, 0.16, 0.08, 0.2, 1.05, 0.15, 0xdc2626);
  },
  hydrant: (k) => {
    k.cyl(0.14, 0.16, 0.6, 0, 0.3, 0, 0xdc2626, 10);
    k.sphere(0.15, 0, 0.62, 0, 0xdc2626, 10, 6);
    k.cyl(0.06, 0.06, 0.4, 0, 0.42, 0, 0xb91c1c, 8, 0, 0, Math.PI / 2);
    k.cyl(0.2, 0.2, 0.06, 0, 0.05, 0, 0x7f1d1d, 10);
  },
  sandbags: (k) => {
    for (let row = 0; row < 3; row++) {
      for (let i = 0; i < 4 - (row === 2 ? 1 : 0); i++) {
        const off = row % 2 ? 0.22 : 0;
        k.sphere(0.24, -0.66 + i * 0.44 + off, 0.13 + row * 0.24, 0, row % 2 ? 0xa39271 : 0xb5a47f, 8, 5, 1.0, 0.55, 1.35);
      }
    }
  },
  boxes: (k) => {
    k.boxB(0.8, 0.5, 0.7, 0, 0, 0, 0xc8a26b);
    k.boxB(0.65, 0.45, 0.6, 0.05, 0.5, 0, 0xb88f58, 0.2);
    k.boxB(0.5, 0.35, 0.45, -0.03, 0.95, 0.03, 0xd4b07a, -0.15);
    k.box(0.82, 0.04, 0.1, 0, 0.5, 0, 0xe8d9b5);
  },
  tv: (k) => {
    k.boxB(0.9, 0.55, 0.12, 0, 0.08, 0, 0x111827);
    k.box(0.8, 0.46, 0.01, 0, 0.355, 0.065, 0x1e3a5f);
    k.boxB(0.3, 0.08, 0.25, 0, 0, 0, 0x1f2937);
  },
  wardrobe: (k) => {
    k.boxB(1.3, 2.1, 0.62, 0, 0, 0, 0x5b3a22);
    k.box(0.02, 1.8, 0.02, 0, 1.05, 0.32, 0x2a1a10);
    k.box(0.04, 0.2, 0.04, -0.1, 1.1, 0.34, 0xd4a017);
    k.box(0.04, 0.2, 0.04, 0.1, 1.1, 0.34, 0xd4a017);
    k.boxB(1.36, 0.08, 0.68, 0, 2.08, 0, 0x4a2e1a);
  },
  bookshelf: (k) => {
    k.boxB(1.4, 2.0, 0.06, 0, 0, -0.17, 0x4a2e1a);
    for (const x of [-0.68, 0.68]) k.boxB(0.05, 2.0, 0.4, x, 0, 0, 0x5b3a22);
    const cols = [0x7f1d1d, 0x1e3a8a, 0x14532d, 0x78350f, 0x581c87, 0x334155, 0xa16207];
    for (let s = 0; s < 4; s++) {
      k.boxB(1.34, 0.04, 0.38, 0, s * 0.5, 0, 0x5b3a22);
      let x = -0.62;
      let i = s * 3;
      while (x < 0.58) {
        const w = 0.05 + ((i * 37) % 7) * 0.01;
        const h = 0.3 + ((i * 13) % 5) * 0.025;
        k.boxB(w, h, 0.26, x + w / 2, s * 0.5 + 0.04, 0.02, cols[i % cols.length]);
        x += w + 0.008;
        i++;
      }
    }
    k.boxB(1.4, 0.05, 0.4, 0, 1.95, 0, 0x4a2e1a);
  },
  bed: (k) => {
    k.boxB(1.5, 0.3, 2.1, 0, 0.1, 0, 0x5b3a22);
    k.boxB(1.4, 0.18, 2.0, 0, 0.4, 0, 0xe5e7eb);
    k.boxB(1.42, 0.06, 1.4, 0, 0.56, 0.3, 0x7c2d12);
    k.boxB(0.5, 0.12, 0.35, -0.35, 0.58, -0.75, 0xf8fafc);
    k.boxB(0.5, 0.12, 0.35, 0.35, 0.58, -0.75, 0xf8fafc);
    k.boxB(1.5, 0.7, 0.08, 0, 0.1, -1.03, 0x4a2e1a);
  },
  clock: (k) => {
    k.boxB(0.55, 1.95, 0.4, 0, 0, 0, 0x4a2e1a);
    k.cyl(0.2, 0.2, 0.03, 0, 1.6, 0.21, 0xf5f5dc, 16, Math.PI / 2);
    k.box(0.02, 0.14, 0.01, 0, 1.65, 0.23, 0x111111);
    k.box(0.1, 0.02, 0.01, 0.04, 1.6, 0.23, 0x111111);
    k.box(0.04, 0.6, 0.01, 0, 0.8, 0.21, 0xd4a017);
    k.cyl(0.08, 0.08, 0.02, 0, 0.5, 0.215, 0xd4a017, 12, Math.PI / 2);
  },
  vase: (k) => {
    k.cyl(0.13, 0.1, 0.1, 0, 0.05, 0, 0x1e40af, 12);
    k.sphere(0.2, 0, 0.32, 0, 0x1d4ed8, 12, 8, 1, 1.2, 1);
    k.cyl(0.08, 0.12, 0.28, 0, 0.62, 0, 0x2563eb, 12);
    k.cyl(0.11, 0.08, 0.05, 0, 0.77, 0, 0xfacc15, 12);
  },
  snowman: (k) => {
    k.sphere(0.45, 0, 0.42, 0, 0xf8fafc, 12, 8);
    k.sphere(0.33, 0, 1.0, 0, 0xf1f5f9, 12, 8);
    k.sphere(0.23, 0, 1.42, 0, 0xffffff, 12, 8);
    k.cone(0.05, 0.25, 0, 1.42, 0.3, 0xf97316, 8, Math.PI / 2);
    k.cyl(0.2, 0.2, 0.22, 0, 1.72, 0, 0x111827, 10);
    k.cyl(0.28, 0.28, 0.03, 0, 1.62, 0, 0x111827, 10);
    k.torus(0.26, 0.05, 0, 1.25, 0, 0xdc2626, Math.PI / 2);
  },
  buoy: (k) => {
    k.cyl(0.42, 0.3, 0.6, 0, 0.3, 0, 0xdc2626, 12);
    k.cyl(0.42, 0.42, 0.12, 0, 0.66, 0, 0xf8fafc, 12);
    k.cyl(0.06, 0.06, 0.55, 0, 0.98, 0, 0x374151, 6);
    k.sphere(0.1, 0, 1.28, 0, 0xfacc15, 8, 6);
  },
  lifebuoy: (k) => {
    k.torus(0.3, 0.1, 0, 0.4, 0, 0xf97316, 0, 0, 0, 16);
    for (let i = 0; i < 4; i++) k.box(0.06, 0.21, 0.21, Math.cos(i * Math.PI / 2) * 0.3, 0.4 + Math.sin(i * Math.PI / 2) * 0.3, 0, 0xf8fafc, 0, 0, i * Math.PI / 2);
  },
  basket: (k) => {
    k.cyl(0.35, 0.28, 0.35, 0, 0.175, 0, 0xc28d4a, 12);
    k.sphere(0.12, -0.1, 0.38, 0.05, 0xdc2626, 8, 6);
    k.sphere(0.11, 0.12, 0.38, -0.05, 0xf97316, 8, 6);
    k.sphere(0.1, 0.02, 0.42, 0.14, 0x84cc16, 8, 6);
    k.torus(0.3, 0.025, 0, 0.36, 0, 0x8b5a2b, Math.PI / 2, 0, 0, 14);
  },
  sofa: (k) => {
    k.boxB(2.0, 0.42, 0.9, 0, 0.08, 0, 0x7c2d12);
    k.boxB(2.0, 0.5, 0.22, 0, 0.35, -0.34, 0x7c2d12);
    for (const x of [-0.92, 0.92]) k.boxB(0.18, 0.62, 0.9, x, 0.08, 0, 0x6b2410);
    for (const x of [-0.45, 0.45]) k.boxB(0.86, 0.12, 0.6, x, 0.5, 0.1, 0x9a3412);
    for (const [x, z] of [[-0.9, -0.38], [0.9, -0.38], [-0.9, 0.38], [0.9, 0.38]]) k.boxB(0.06, 0.08, 0.06, x, 0, z, 0x1f1206);
  },
  lamp: (k) => {
    k.cyl(0.18, 0.2, 0.05, 0, 0.025, 0, 0x1f2937, 10);
    k.cyl(0.025, 0.025, 1.25, 0, 0.65, 0, 0x9ca3af, 6);
    k.cyl(0.13, 0.22, 0.32, 0, 1.4, 0, 0xfef3c7, 12);
  },
};

export function propGeometry(type) {
  if (cache.has(type)) return cache.get(type);
  const k = new Kit();
  (BUILDERS[type] || BUILDERS.crate)(k);
  const g = k.geometry();
  g.userData.shared = true;
  cache.set(type, g);
  return g;
}

export function propMesh(type, opts = {}) {
  const mesh = new GL.Mesh(propGeometry(type), vcMaterial());
  mesh.castShadow = opts.shadow !== false;
  mesh.receiveShadow = true;
  return mesh;
}

export function propEmissive(type) {
  return type === 'lamppost' || type === 'lamp';
}

export { PROPS };
