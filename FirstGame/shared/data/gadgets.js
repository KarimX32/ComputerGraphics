export const GADGETS = {
  grenade: {
    id: 'grenade', name: 'Frag Grenade', count: 1, fuse: 3.0, throwSpeed: 25, minSpeed: 9, bounce: 0.38,
    damage: 100, innerRadius: 2, radius: 6, selfMult: 0.5,
    desc: 'Hold to throw further and cook it (3s fuse). 100 dmg core, falls off to 6m.',
  },
  smoke: {
    id: 'smoke', name: 'Smoke', count: 2, fuse: 4.5, throwSpeed: 27, minSpeed: 9, bounce: 0.3,
    radius: 4.5, duration: 15,
    desc: 'Hold to throw further. Pops where it lands: 4.5m cloud for 15s that blocks vision, not bullets.',
  },
  stun: {
    id: 'stun', name: 'Stun', count: 1, fuse: 1.6, throwSpeed: 25, minSpeed: 9, bounce: 0.35,
    radius: 14, maxBlind: 3, slow: 0.35, slowTime: 1.5,
    desc: 'Blinds and slows anyone looking at it within 14m.',
  },
  claymore: {
    id: 'claymore', name: 'Claymore', count: 1, placeRange: 2.5, armTime: 1.2,
    triggerRange: 3, cone: Math.PI / 3, damage: 110, radius: 4,
    desc: 'Tripwire mine. 110 dmg cone. One bullet destroys it.',
  },
};

export const GADGET_IDS = Object.keys(GADGETS);

/** Holding the gadget button longer throws harder: full power after CHARGE_TIME seconds. */
export const CHARGE_TIME = 0.9;
export const throwPower = (hold) => Math.max(0, Math.min(1, hold / CHARGE_TIME));
export function throwSpeedFor(def, hold) {
  const p = throwPower(hold);
  const e = p * (2 - p); // ease-out: short taps still lob a useful distance
  return (def.minSpeed || 9) + ((def.throwSpeed || 20) - (def.minSpeed || 9)) * e;
}
