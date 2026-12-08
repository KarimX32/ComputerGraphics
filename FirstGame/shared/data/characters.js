// The seven playable characters. Palette colours are used by CharacterFactory.
import { WEAPONS } from './weapons.js';
import { defaultSight } from './attachments.js';
import { GADGETS } from './gadgets.js';

export const CHARACTERS = {
  blitz: {
    id: 'blitz', name: 'Blitz', role: 'Entry', hp: 100, speed: 1.05,
    primaries: ['viper', 'scatter'], secondaries: ['buzz', 'snub'], gadgets: ['grenade', 'stun', 'smoke'],
    ability: { id: 'dash', name: 'Dash', key: 'Q', charges: 2, cooldown: 10, distance: 7, duration: 0.18,
      desc: 'Burst 7m in your move direction. 2 charges.' },
    look: { skin: 0xc68642, body: 0xf97316, body2: 0x1f2937, accent: 0xfde047, acc: 'visor' },
    bio: 'Street racer turned breacher. First in, first out.',
  },
  warden: {
    id: 'warden', name: 'Warden', role: 'Tank', hp: 125, speed: 0.92,
    primaries: ['hammer', 'thumper'], secondaries: ['magnum', 'pip'], gadgets: ['claymore', 'grenade', 'smoke'],
    ability: { id: 'barrier', name: 'Barrier', key: 'Q', charges: 1, cooldown: 25, hp: 350, duration: 10,
      desc: 'Deploy a 3m energy wall (350 HP, 10s) that blocks bullets.' },
    look: { skin: 0x8d5524, body: 0x6b7280, body2: 0x374151, accent: 0x38bdf8, acc: 'helmet' },
    bio: 'Riot-squad veteran. Holds the line so you don\'t have to.',
  },
  echo: {
    id: 'echo', name: 'Echo', role: 'Recon', hp: 100, speed: 1.0,
    primaries: ['striker', 'ranger'], secondaries: ['pip', 'buzz'], gadgets: ['smoke', 'stun', 'claymore'],
    ability: { id: 'pulse', name: 'Pulse Dart', key: 'Q', charges: 1, cooldown: 25, radius: 15, duration: 3,
      desc: 'Fire a dart that reveals enemies within 15m through walls for 3s.' },
    look: { skin: 0xf1c27d, body: 0x0f766e, body2: 0x134e4a, accent: 0x5eead4, acc: 'hood' },
    bio: 'Signals analyst. Hears everything, misses nothing.',
  },
  nova: {
    id: 'nova', name: 'Nova', role: 'Support', hp: 100, speed: 1.0,
    primaries: ['lancer', 'hornet'], secondaries: ['pip', 'snub'], gadgets: ['smoke', 'stun', 'grenade'],
    ability: { id: 'mend', name: 'Mend Field', key: 'Q', charges: 1, cooldown: 30, radius: 5, duration: 5, hps: 20,
      desc: 'Drop an orb that heals allies 20 HP/s within 5m for 5s.' },
    look: { skin: 0xffdbac, body: 0xf8fafc, body2: 0xec4899, accent: 0xf9a8d4, acc: 'halo' },
    bio: 'Field medic with a drone that never sleeps.',
  },
  phantom: {
    id: 'phantom', name: 'Phantom', role: 'Stealth', hp: 100, speed: 1.0,
    primaries: ['longshot', 'viper'], secondaries: ['magnum', 'buzz'], gadgets: ['claymore', 'smoke', 'stun'],
    ability: { id: 'cloak', name: 'Cloak', key: 'Q', charges: 1, cooldown: 25, duration: 5,
      desc: 'Turn nearly invisible and silent for 5s. Firing breaks it.' },
    look: { skin: 0xe0ac69, body: 0x1e1b4b, body2: 0x111827, accent: 0xa78bfa, acc: 'mask' },
    bio: 'Nobody has seen Phantom\'s face. Nobody who talks, anyway.',
  },
  rook: {
    id: 'rook', name: 'Rook', role: 'Demolition', hp: 100, speed: 1.0,
    primaries: ['tempest', 'scatter'], secondaries: ['snub', 'magnum'], gadgets: ['grenade', 'claymore', 'stun'],
    ability: { id: 'slug', name: 'Shock Slug', key: 'Q', charges: 1, cooldown: 18, damage: 55, radius: 3.5, knock: 13, selfDamage: 15, speed: 45,
      desc: 'Explosive slug: 55 dmg in 3.5m + knockback. Rocket-jump it.' },
    look: { skin: 0xc68642, body: 0x4d7c0f, body2: 0x3f3f1f, accent: 0xfbbf24, acc: 'tube' },
    bio: 'Demolitions expert. Doors are a suggestion.',
  },
  kite: {
    id: 'kite', name: 'Kite', role: 'Mobility', hp: 100, speed: 1.03,
    primaries: ['lancer', 'longshot'], secondaries: ['pip', 'magnum'], gadgets: ['smoke', 'grenade', 'stun'],
    ability: { id: 'grapple', name: 'Grapple', key: 'Q', charges: 1, cooldown: 12, range: 25, pull: 22,
      desc: 'Hook a surface within 25m and zip to it. Jump to cancel.' },
    look: { skin: 0xffdbac, body: 0xfacc15, body2: 0x1d4ed8, accent: 0xef4444, acc: 'scarf' },
    bio: 'Rooftop courier. Gravity is more of a guideline.',
  },
};

export const CHARACTER_IDS = Object.keys(CHARACTERS);

export function defaultLoadout(charId) {
  const c = CHARACTERS[charId] || CHARACTERS.blitz;
  return {
    primary: c.primaries[0], pSight: defaultSight(WEAPONS[c.primaries[0]]), pMuzzle: 'none',
    secondary: c.secondaries[0], sSight: 'iron', sMuzzle: 'none',
    gadget: c.gadgets[0],
  };
}

/** Validates a loadout against a character's allowed kit; invalid parts fall back to defaults. */
export function sanitizeLoadout(charId, lo = {}) {
  const c = CHARACTERS[charId] || CHARACTERS.blitz;
  const d = defaultLoadout(c.id);
  const out = { ...d };
  if (c.primaries.includes(lo.primary)) out.primary = lo.primary;
  if (c.secondaries.includes(lo.secondary)) out.secondary = lo.secondary;
  const pw = WEAPONS[out.primary], sw = WEAPONS[out.secondary];
  out.pSight = pw.sights.includes(lo.pSight) ? lo.pSight : defaultSight(pw);
  out.pMuzzle = pw.muzzles.includes(lo.pMuzzle) ? lo.pMuzzle : 'none';
  out.sSight = sw.sights.includes(lo.sSight) ? lo.sSight : defaultSight(sw);
  out.sMuzzle = sw.muzzles.includes(lo.sMuzzle) ? lo.sMuzzle : 'none';
  out.gadget = c.gadgets.includes(lo.gadget) && GADGETS[lo.gadget] ? lo.gadget : d.gadget;
  return out;
}
