// Game mode catalogue. `settings` are host-adjustable sliders shown in the lobby.

export const NORMAL_MAPS = ['dusthaven', 'harborline', 'frostpeak'];

export const MODES = {
  showdown: {
    id: 'showdown', name: 'Team Showdown', short: 'SHOWDOWN', teams: true, maxPlayers: 6,
    maps: NORMAL_MAPS, loadout: true, abilities: true,
    desc: 'Round-based elimination. First to 4 rounds wins — at 3-3 it becomes first to 5.',
    settings: {},
  },
  relic: {
    id: 'relic', name: 'Relic Rush', short: 'RELIC RUSH', teams: true, maxPlayers: 6,
    maps: NORMAL_MAPS, loadout: true, abilities: true,
    desc: 'Extract relic coins from vaults (hold E, 1.3s). Most coins when time runs out wins — a tie goes to sudden death (next coin wins). Hold 6+ with the lead for 10s to win early. Die and you drop them all; loose coins vanish after 30s.',
    settings: { time: { label: 'Match time (min)', min: 3, max: 5, step: 1, def: 4 } },
  },
  ffa: {
    id: 'ffa', name: 'Free For All', short: 'FFA', teams: false, maxPlayers: 6,
    maps: NORMAL_MAPS, loadout: true, abilities: true,
    desc: 'Everyone for themselves. Most kills when the timer ends wins.',
    settings: { time: { label: 'Match time (min)', min: 3, max: 7, step: 1, def: 5 } },
  },
  range: {
    id: 'range', name: 'Target Range', short: 'TARGET RANGE', teams: 'optional', maxPlayers: 6,
    maps: ['range'], loadout: false, abilities: false,
    desc: 'Laser blasters only. Be the fastest to hit each target. Gets faster over time.',
    settings: {
      time: { label: 'Match time (min)', min: 1, max: 3, step: 1, def: 2 },
      teamplay: { label: 'Team scores', type: 'bool', def: false },
    },
  },
  hideseek: {
    id: 'hideseek', name: 'Hide & Seek', short: 'HIDE & SEEK', teams: false, maxPlayers: 6,
    maps: ['manor'], loadout: false, abilities: true,
    desc: '1 seeker with a red-dot pistol vs up to 5 hiders. One shot and you\'re found.',
    settings: {
      hide: { label: 'Hiding time (min)', min: 1, max: 3, step: 1, def: 1 },
      seek: { label: 'Seeking time (min)', min: 3, max: 7, step: 1, def: 4 },
    },
  },
  prophunt: {
    id: 'prophunt', name: 'Prop Hunt', short: 'PROP HUNT', teams: true, maxPlayers: 6,
    maps: NORMAL_MAPS, loadout: true, abilities: true,
    desc: 'Props disguise as objects (F) and whistle (Z). Hunters lose 10 HP for shooting fake props. 2 hits kill a prop.',
    settings: {
      hide: { label: 'Hiding time (min)', min: 1, max: 3, step: 1, def: 1 },
      seek: { label: 'Seeking time (min)', min: 3, max: 10, step: 1, def: 4 },
      autoWhistle: { label: 'Auto-whistle every (s, 0 = off)', min: 0, max: 60, step: 5, def: 0 },
    },
  },
};

export const MODE_IDS = Object.keys(MODES);

export function defaultSettings(modeId) {
  const out = {};
  for (const [k, s] of Object.entries(MODES[modeId].settings)) out[k] = s.def;
  return out;
}

export function sanitizeSettings(modeId, input = {}) {
  const out = defaultSettings(modeId);
  for (const [k, s] of Object.entries(MODES[modeId].settings)) {
    if (!(k in input)) continue;
    if (s.type === 'bool') out[k] = !!input[k];
    else {
      const v = Number(input[k]);
      if (Number.isFinite(v)) out[k] = Math.min(s.max, Math.max(s.min, Math.round(v / s.step) * s.step));
    }
  }
  return out;
}

/** Whether a mode is currently played in teams given its settings. */
export function isTeamMode(modeId, settings = {}) {
  const t = MODES[modeId].teams;
  if (t === 'optional') return !!settings.teamplay;
  return !!t;
}
