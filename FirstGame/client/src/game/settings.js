// Persistent client settings (localStorage).
const KEY = 'overdrive.settings.v1';

export const DEFAULT_BINDS = {
  forward: 'KeyW', back: 'KeyS', left: 'KeyA', right: 'KeyD', jump: 'Space', sprint: 'ShiftLeft', crouch: 'KeyC',
  reload: 'KeyR', ability: 'KeyQ', gadget: 'KeyG', interact: 'KeyE', transform: 'KeyF', whistle: 'KeyZ',
  primary: 'Digit1', secondary: 'Digit2', melee: 'Digit3', scoreboard: 'Tab', chat: 'Enter',
};

export const BIND_LABELS = {
  forward: 'Move forward', back: 'Move back', left: 'Strafe left', right: 'Strafe right', jump: 'Jump', sprint: 'Sprint', crouch: 'Crouch (slide while sprinting)',
  reload: 'Reload (props: lock rotation)', ability: 'Ability', gadget: 'Gadget (hold to cook/aim)', interact: 'Extract / interact',
  transform: 'Transform (prop) / light', whistle: 'Whistle (prop)', primary: 'Primary', secondary: 'Secondary', melee: 'Knife',
  scoreboard: 'Scoreboard', chat: 'Chat',
};

const DEFAULTS = {
  name: '',
  sens: 1.0,
  adsSens: 0.8,
  fov: 90,
  volMaster: 0.8,
  volSfx: 0.9,
  volMusic: 0.5,
  quality: 'high',
  hrtf: true,
  showFps: false,
  crosshair: { style: 'cross', color: '#22d3ee', size: 8, gap: 5, thick: 2, dot: true },
  binds: { ...DEFAULT_BINDS },
  loadouts: {}, // per character: last chosen loadout
  viewBob: true,
};

export function loadSettings() {
  let s = {};
  try { s = JSON.parse(localStorage.getItem(KEY) || '{}'); } catch { s = {}; }
  const out = { ...DEFAULTS, ...s };
  out.crosshair = { ...DEFAULTS.crosshair, ...(s.crosshair || {}) };
  out.binds = { ...DEFAULT_BINDS, ...(s.binds || {}) };
  // v2: Shift became sprint and crouch moved to C (only migrate players still on the old default)
  if (!s.bindsV2) {
    if (out.binds.crouch === 'ShiftLeft') { out.binds.crouch = 'KeyC'; out.binds.sprint = 'ShiftLeft'; }
    out.bindsV2 = true;
  }
  out.loadouts = { ...(s.loadouts || {}) };
  if (!out.name) out.name = 'Agent' + Math.floor(100 + Math.random() * 900);
  return out;
}

export function saveSettings(s) {
  try { localStorage.setItem(KEY, JSON.stringify(s)); } catch { /* storage may be blocked */ }
}

export function keyLabel(code) {
  if (!code) return '—';
  return code.replace(/^Key/, '').replace(/^Digit/, '').replace('ShiftLeft', 'L-Shift').replace('ShiftRight', 'R-Shift')
    .replace('ControlLeft', 'L-Ctrl').replace('AltLeft', 'L-Alt').replace('Space', 'Space');
}
