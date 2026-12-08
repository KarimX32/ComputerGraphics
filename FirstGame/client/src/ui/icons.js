// Hand-drawn inline SVG icons (abilities, gadgets, modes, misc).
const svg = (body, vb = '0 0 24 24') => `<svg viewBox="${vb}" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${body}</svg>`;

export const ICONS = {
  // abilities
  dash: svg('<path d="M3 12h11"/><path d="M3 7h7"/><path d="M3 17h7"/><path d="M14 6l6 6-6 6"/>'),
  barrier: svg('<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z"/><path d="M8 11h8M8 15h8"/>'),
  pulse: svg('<circle cx="12" cy="12" r="2"/><path d="M7.5 7.5a6.4 6.4 0 0 0 0 9M16.5 7.5a6.4 6.4 0 0 1 0 9"/><path d="M4.6 4.6a10.6 10.6 0 0 0 0 14.8M19.4 4.6a10.6 10.6 0 0 1 0 14.8"/>'),
  mend: svg('<path d="M12 21s-7-4.4-7-10a4 4 0 0 1 7-2.6A4 4 0 0 1 19 11c0 5.6-7 10-7 10z"/><path d="M12 9v6M9 12h6"/>'),
  cloak: svg('<path d="M2 12s3.6-7 10-7 10 7 10 7-3.6 7-10 7S2 12 2 12z" stroke-dasharray="3 2.5"/><circle cx="12" cy="12" r="3"/>'),
  slug: svg('<path d="M4 20l8-8"/><path d="M12 12l3-6 3 3-6 3"/><circle cx="18" cy="6" r="3"/><path d="M3 15l2 2M7 21l-2-2"/>'),
  grapple: svg('<path d="M4 20l9-9"/><path d="M13 11l2-7 2 4 4 2-7 2z"/>'),
  // gadgets
  grenade: svg('<circle cx="11" cy="14" r="6"/><path d="M11 8V5h4"/><path d="M15 5l3-2"/><path d="M8 13h6"/>'),
  smoke: svg('<path d="M6 17a4 4 0 0 1 .5-8 5.5 5.5 0 0 1 10.6 1.3A3.5 3.5 0 0 1 17 17z"/><path d="M8 21h8"/>'),
  stun: svg('<path d="M13 2L4 14h7l-1 8 9-12h-7z"/>'),
  claymore: svg('<rect x="4" y="9" width="16" height="8" rx="1"/><path d="M8 17v3M16 17v3"/><path d="M12 9V5"/><path d="M9 4l3-2 3 2" stroke-dasharray="2 1.5"/>'),
  // modes
  showdown: svg('<path d="M4 20L16 8"/><path d="M14 6l4 4"/><path d="M20 20L8 8"/><path d="M10 6L6 10"/>'),
  relic: svg('<circle cx="12" cy="12" r="8"/><path d="M12 7l1.6 3.3 3.4.4-2.5 2.4.7 3.4L12 15l-3.2 1.5.7-3.4L7 10.7l3.4-.4z"/>'),
  ffa: svg('<circle cx="12" cy="12" r="8"/><circle cx="12" cy="12" r="3"/><path d="M12 2v4M12 18v4M2 12h4M18 12h4"/>'),
  range: svg('<circle cx="12" cy="12" r="9"/><circle cx="12" cy="12" r="5"/><circle cx="12" cy="12" r="1.5"/>'),
  hideseek: svg('<path d="M3 12s3.5-6 9-6 9 6 9 6-3.5 6-9 6-9-6-9-6z"/><path d="M4 4l16 16"/>'),
  prophunt: svg('<rect x="5" y="8" width="14" height="12" rx="1"/><path d="M5 12h14M12 8v12"/><path d="M9 5c0-1.7 1.3-3 3-3s3 1.3 3 3"/>'),
  // misc
  skull: svg('<path d="M12 3a8 8 0 0 0-5 14.2V20h10v-2.8A8 8 0 0 0 12 3z"/><circle cx="9" cy="11" r="1.6"/><circle cx="15" cy="11" r="1.6"/><path d="M10 20v-2M14 20v-2"/>'),
  head: svg('<circle cx="12" cy="9" r="5"/><path d="M9 21h6"/><path d="M12 14v7"/><path d="M8 8.5h8" stroke-width="1.5"/>'),
  crown: svg('<path d="M3 18h18l-2-10-5 4-2-7-2 7-5-4z"/>'),
  copy: svg('<rect x="8" y="8" width="13" height="13" rx="2"/><path d="M16 8V5a2 2 0 0 0-2-2H5a2 2 0 0 0-2 2v9a2 2 0 0 0 2 2h3"/>'),
  gear: svg('<circle cx="12" cy="12" r="3"/><path d="M19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z"/>'),
  swap: svg('<path d="M7 4L3 8l4 4"/><path d="M3 8h13"/><path d="M17 20l4-4-4-4"/><path d="M21 16H8"/>'),
  kick: svg('<path d="M18 6L6 18M6 6l12 12"/>'),
  check: svg('<path d="M4 12l5 5L20 6"/>'),
  lock: svg('<rect x="5" y="11" width="14" height="10" rx="2"/><path d="M8 11V7a4 4 0 0 1 8 0v4"/>'),
  whistle: svg('<path d="M3 11h9a5 5 0 1 1-5 5"/><path d="M12 11V7h5"/><circle cx="12" cy="16" r="1.5"/>'),
  coin: svg('<circle cx="12" cy="12" r="8"/><path d="M12 7v10M9.5 9.5h4a1.5 1.5 0 0 1 0 3h-3a1.5 1.5 0 0 0 0 3h4"/>'),
  heart: svg('<path d="M12 21s-7-4.4-7-10a4 4 0 0 1 7-2.6A4 4 0 0 1 19 11c0 5.6-7 10-7 10z"/>'),
  shield: svg('<path d="M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z"/>'),
  play: svg('<path d="M7 4l13 8-13 8z" fill="currentColor"/>'),
  users: svg('<circle cx="9" cy="8" r="3.5"/><path d="M2.5 20a6.5 6.5 0 0 1 13 0"/><circle cx="17" cy="9" r="2.5"/><path d="M16 14.2a5 5 0 0 1 5.5 4.8"/>'),
  leave: svg('<path d="M15 4h4a1 1 0 0 1 1 1v14a1 1 0 0 1-1 1h-4"/><path d="M10 16l-4-4 4-4"/><path d="M6 12h10"/>'),
  bot: svg('<rect x="5" y="8" width="14" height="11" rx="2"/><path d="M12 8V4"/><circle cx="12" cy="3.5" r="1"/><circle cx="9" cy="13" r="1.3" fill="currentColor"/><circle cx="15" cy="13" r="1.3" fill="currentColor"/><path d="M9.5 16.5h5M3 12v3M21 12v3"/>'),
  dice: svg('<rect x="4" y="4" width="16" height="16" rx="3"/><circle cx="9" cy="9" r="1" fill="currentColor"/><circle cx="15" cy="15" r="1" fill="currentColor"/><circle cx="15" cy="9" r="1" fill="currentColor"/><circle cx="9" cy="15" r="1" fill="currentColor"/>'),
};

export function icon(name) { return ICONS[name] || ''; }
