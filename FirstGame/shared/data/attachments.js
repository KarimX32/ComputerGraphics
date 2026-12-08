// Sights change ADS zoom / speed. Muzzles change recoil, damage and sound.

export const SIGHTS = {
  iron: { id: 'iron', name: 'Iron Sights', zoom: 1.0, adsTimeMult: 1.0, overlay: null },
  reddot: { id: 'reddot', name: 'Red Dot', zoom: 1.25, adsTimeMult: 1.0, overlay: 'dot' },
  holo: { id: 'holo', name: 'Holographic', zoom: 1.5, adsTimeMult: 1.05, overlay: 'holo' },
  acog: { id: 'acog', name: 'ACOG 2.5x', zoom: 2.5, adsTimeMult: 1.25, overlay: 'acog' },
  scope4: { id: 'scope4', name: 'Scope 3x', zoom: 3, adsTimeMult: 1.3, overlay: 'scope' },
  scope8: { id: 'scope8', name: 'Scope 5x', zoom: 5, adsTimeMult: 1.4, overlay: 'scope' },
};

export const MUZZLES = {
  none: { id: 'none', name: 'No Muzzle', recoilMult: 1, damageMult: 1, soundRange: 1, flash: true, minimap: true },
  suppressor: {
    id: 'suppressor', name: 'Suppressor', recoilMult: 1.15, damageMult: 1, soundRange: 0.4, flash: false, minimap: false,
    desc: '+15% recoil, quieter shots, no muzzle flash, hidden from minimap',
  },
  compensator: {
    id: 'compensator', name: 'Compensator', recoilMult: 0.7, damageMult: 0.9, soundRange: 1.1, flash: true, minimap: true,
    desc: '-30% recoil, -10% damage',
  },
};

export function defaultSight(weapon) {
  return weapon.defaultSight || weapon.sights[0];
}
