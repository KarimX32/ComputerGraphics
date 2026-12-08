// Which reload animation each gun uses, and the sound cues along it.
// Cue: [progress 0..1, sound, volume, onlyWhenEmpty]. The viewmodel plays them for you as the
// animation passes each point; other players' reloads play the same list on a timer.
export function reloadStyle(w) {
  const k = w.model.kind;
  if (w.reloadPerShell) return 'shell';
  if (k === 'revolver') return 'revolver';
  if (k === 'sawedoff') return 'breakopen';
  if (k === 'sniper') return 'bolt';
  if (k === 'lmg') return 'lmg';
  if (k === 'pistol' || k === 'machinepistol') return 'pistol';
  return 'rifle'; // rifles, DMR, SMGs and the box-fed auto shotgun
}

export const RELOAD_CUES = {
  rifle: [[0.04, 'gear', 0.5], [0.17, 'magOut', 0.9], [0.4, 'pouch', 0.55], [0.6, 'magIn', 1], [0.78, 'rackBack', 0.9, 1], [0.86, 'rackFwd', 1, 1]],
  pistol: [[0.12, 'magOutP', 0.9], [0.38, 'pouch', 0.45], [0.58, 'magIn', 0.9], [0.8, 'slideRel', 1, 1]],
  revolver: [[0.1, 'cylOpen', 0.9], [0.24, 'ejectShells', 0.8], [0.6, 'shellsIn', 0.85], [0.84, 'cylClose', 1]],
  breakopen: [[0.1, 'breakOpen', 1], [0.22, 'ejectShells', 0.6], [0.5, 'shell', 0.9], [0.63, 'shell', 0.9], [0.84, 'breakClose', 1]],
  bolt: [[0.06, 'boltUp', 0.9], [0.13, 'boltBack', 0.9], [0.3, 'magOut', 0.9], [0.6, 'magIn', 1], [0.8, 'boltFwd', 1], [0.87, 'boltDown', 0.9]],
  lmg: [[0.07, 'coverOpen', 1], [0.2, 'magOut', 1], [0.38, 'pouch', 0.55], [0.55, 'magIn', 1], [0.68, 'belt', 0.7], [0.8, 'coverClose', 1], [0.87, 'rackBack', 0.9, 1], [0.93, 'rackFwd', 1, 1]],
  shell: [], // each shell's sound comes from the sim's own 'shell' event
};

/** Sounds after each pump / bolt shot: [delay as a fraction of the fire interval, sound]. */
export const CYCLE_CUES = {
  pump: [[0.26, 'pumpBack'], [0.5, 'pumpFwd']],
  bolt: [[0.14, 'boltUp'], [0.27, 'boltBack'], [0.5, 'boltFwd'], [0.62, 'boltDown']],
};
