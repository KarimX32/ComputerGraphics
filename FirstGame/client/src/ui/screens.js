// Menu screens: main menu, lobby, map carousel, character/loadout select, loading, results.
import { TEAM, TEAM_NAMES, TEAM_COLORS, TEAM_SIZE, SELECT_TIME } from '../../../shared/constants.js';
import { MODES, MODE_IDS, isTeamMode } from '../../../shared/data/modes.js';
import { CHARACTERS, CHARACTER_IDS, defaultLoadout, sanitizeLoadout } from '../../../shared/data/characters.js';
import { WEAPONS, fireInterval } from '../../../shared/data/weapons.js';
import { SIGHTS, MUZZLES } from '../../../shared/data/attachments.js';
import { GADGETS } from '../../../shared/data/gadgets.js';
import { MAP_INFO, loadMap } from '../../../shared/maps/index.js';
import { mulberry32 } from '../../../shared/rng.js';
import { saveSettings } from '../game/settings.js';
import { esc, toast, fmtTime } from './dom.js';
import { icon } from './icons.js';
import { weaponThumb, charThumb, CharacterStage } from './preview.js';

const LOGO = `<svg class="logo-mark" viewBox="0 0 64 64" aria-hidden="true"><path d="M8 40 32 6l24 34H46L32 20 18 40z" fill="#22d3ee"/><path d="M18 58 32 38l14 20z" fill="#fb923c"/></svg>`;

// ===================================================================== map thumbnails
const mapThumbCache = new Map();
export function mapThumb(id, w = 320, h = 200) {
  const key = id + w;
  if (mapThumbCache.has(key)) return mapThumbCache.get(key);
  const { data } = loadMap(id);
  const c = document.createElement('canvas');
  c.width = w; c.height = h;
  const g = c.getContext('2d');
  const info = MAP_INFO[id];
  const grad = g.createLinearGradient(0, 0, w, h);
  grad.addColorStop(0, '#0b0f1c');
  grad.addColorStop(1, info.color + '55');
  g.fillStyle = grad;
  g.fillRect(0, 0, w, h);
  const half = (data.size || 70) / 2 + 2;
  const C = Math.cos(Math.PI / 6), S = Math.sin(Math.PI / 6);
  const sc = Math.min(w / (half * 2 * C * 2), h / (half * 2 * S * 2 + 14)) * 0.98;
  const ox = w / 2, oy = h / 2 + 6 * sc;
  const P = (x, y, z) => [ox + (x - z) * C * sc, oy + (x + z) * S * sc - y * sc];
  const boxes = data.boxes.filter((b) => b.vis !== false && b.solid && b.mat !== 'invis' && b.mat !== 'prop')
    .sort((a, b) => (a.min[0] + a.min[2] + a.max[0] + a.max[2]) - (b.min[0] + b.min[2] + b.max[0] + b.max[2]) || a.max[1] - b.max[1]);
  const poly = (pts, fill) => { g.fillStyle = fill; g.beginPath(); pts.forEach(([px, py], i) => (i ? g.lineTo(px, py) : g.moveTo(px, py))); g.closePath(); g.fill(); };
  for (const b of boxes) {
    const [x0, y0, z0] = b.min, [x1, y1, z1] = b.max;
    const lit = Math.min(1, 0.45 + y1 / 16);
    const base = y1 < 0.3 ? [70, 78, 96] : [170, 180, 200];
    const col = (k) => `rgb(${base[0] * lit * k | 0},${base[1] * lit * k | 0},${base[2] * lit * k | 0})`;
    poly([P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1)], col(0.62));
    poly([P(x1, y0, z0), P(x1, y0, z1), P(x1, y1, z1), P(x1, y1, z0)], col(0.8));
    poly([P(x0, y1, z0), P(x1, y1, z0), P(x1, y1, z1), P(x0, y1, z1)], col(1));
  }
  const vg = g.createLinearGradient(0, h * 0.55, 0, h);
  vg.addColorStop(0, 'rgba(5,7,14,0)');
  vg.addColorStop(1, 'rgba(5,7,14,0.9)');
  g.fillStyle = vg;
  g.fillRect(0, 0, w, h);
  const url = c.toDataURL('image/png');
  mapThumbCache.set(key, url);
  return url;
}

// ===================================================================== base
class Screen {
  constructor(app) { this.app = app; this.root = null; }
  mount(container) { this.root = document.createElement('div'); this.root.className = 'screen ' + (this.cls || ''); container.append(this.root); this.render(); }
  unmount() { this.root?.remove(); this.root = null; }
  update() {}
  frame() {}
}

// ===================================================================== main menu
export class MenuScreen extends Screen {
  constructor(app) { super(app); this.cls = 'menu'; }

  render() {
    const s = this.app.settings;
    const code = (location.hash || '').replace('#', '').toUpperCase().slice(0, 5);
    this.root.innerHTML = `
      <div class="menu-left">
        <div class="brand">${LOGO}<div><h1>BoomGL</h1><p>Agents · gadgets · six ways to play</p></div></div>
        <label class="field"><span>NICKNAME</span><input id="m-name" maxlength="16" value="${esc(s.name)}" autocomplete="off" spellcheck="false" /></label>
        <button class="btn primary big" id="m-play">${icon('play')} PLAY <small>create a room</small></button>
        <div class="join-row">
          <input id="m-code" maxlength="5" placeholder="ROOM CODE" value="${esc(code)}" autocomplete="off" spellcheck="false" />
          <button class="btn" id="m-join">JOIN</button>
        </div>
        <div class="menu-links">
          <button class="btn ghost" id="m-settings">${icon('gear')} Settings</button>
          <button class="btn ghost" id="m-agents">${icon('users')} Agents</button>
          <button class="btn ghost" id="m-help">How to play</button>
        </div>
        <div class="conn-state ${this.app.conn.open ? 'ok' : ''}">${this.app.conn.open ? 'Connected to server' : 'Connecting…'}</div>
      </div>
      <div class="menu-right">
        <div class="mode-strip">${MODE_IDS.map((id) => `<div class="mode-pill">${icon(id)}<span>${MODES[id].name}</span></div>`).join('')}</div>
        <div class="char-strip">${CHARACTER_IDS.map((id) => `<button class="char-chip" data-char="${id}" title="Set up ${CHARACTERS[id].name}'s loadout" style="--ac:#${CHARACTERS[id].look.body.toString(16).padStart(6, '0')}"><img alt="" src="${charThumb(id)}" /><b>${CHARACTERS[id].name}</b><small>${s.lastChar === id ? '★ MAIN' : CHARACTERS[id].role}</small></button>`).join('')}</div>
      </div>
      <footer class="menu-foot">karimamr.me · everything here (models, textures, sounds) is generated in code</footer>`;
    const $ = (id) => this.root.querySelector(id);
    const name = () => { s.name = $('#m-name').value.trim().slice(0, 16) || s.name; saveSettings(s); return s.name; };
    $('#m-play').onclick = () => { this.app.audio.ui(); this.app.createRoom(name()); };
    $('#m-join').onclick = () => {
      const c = $('#m-code').value.trim().toUpperCase();
      if (c.length !== 5) return toast('Enter the 5-letter room code', 'err');
      this.app.audio.ui();
      this.app.joinRoom(c, name());
    };
    $('#m-code').onkeydown = (e) => { if (e.key === 'Enter') $('#m-join').click(); };
    $('#m-code').oninput = (e) => { e.target.value = e.target.value.toUpperCase().replace(/[^A-Z0-9]/g, ''); };
    $('#m-settings').onclick = () => this.app.openSettings();
    $('#m-help').onclick = () => helpModal();
    $('#m-agents').onclick = () => { this.app.audio.ui(); agentsModal(this.app); };
    for (const chip of this.root.querySelectorAll('.char-chip')) chip.onclick = () => { this.app.audio.ui(); agentsModal(this.app, chip.dataset.char); };
  }

  update() {
    const el = this.root?.querySelector('.conn-state');
    if (el) { el.textContent = this.app.conn.open ? 'Connected to server' : 'Connecting…'; el.classList.toggle('ok', this.app.conn.open); }
  }
}

function helpModal() {
  const wrap = document.createElement('div');
  wrap.className = 'modal-wrap';
  wrap.innerHTML = `<div class="modal help">
    <div class="modal-head"><h2>HOW TO PLAY</h2><button class="icon-btn" data-close aria-label="Close">✕</button></div>
    <div class="modal-body help-grid">
      <section><h3>Controls</h3><ul class="keys">
        <li><kbd>W A S D</kbd> move</li><li><kbd>Space</kbd> jump</li><li><kbd>Shift</kbd> sprint</li><li><kbd>C</kbd> crouch · while sprinting: slide</li>
        <li><kbd>LMB</kbd> fire · <kbd>RMB</kbd> aim</li><li><kbd>R</kbd> reload</li><li><kbd>1 2 3</kbd> / wheel: switch weapon</li>
        <li><kbd>Q</kbd> ability</li><li><kbd>G</kbd> hold to cook / aim gadget, release to throw</li><li><kbd>E</kbd> extract relic · open doors · grab ziplines</li>
        <li><kbd>F</kbd> become a prop / toggle light</li><li><kbd>Z</kbd> whistle (prop)</li><li><kbd>Tab</kbd> scoreboard · <kbd>Enter</kbd> chat</li></ul></section>
      <section><h3>Modes</h3>${MODE_IDS.map((id) => `<p><b>${icon(id)} ${MODES[id].name}</b><br>${esc(MODES[id].desc)}</p>`).join('')}</section>
      <section><h3>Attachments</h3>
        <p><b>Suppressor</b> ${esc(MUZZLES.suppressor.desc)}</p><p><b>Compensator</b> ${esc(MUZZLES.compensator.desc)}</p>
        <p><b>Sights</b> Red dot 1.25×, Holo 1.5×, ACOG 2.5×, Scopes 3×/5× (slower to aim).</p>
        <h3>Gadgets</h3>${Object.values(GADGETS).map((g) => `<p><b>${icon(g.id)} ${g.name}</b> ${esc(g.desc || '')}</p>`).join('')}</section>
    </div></div>`;
  document.body.append(wrap);
  wrap.onclick = (e) => { if (e.target === wrap || e.target.closest('[data-close]')) wrap.remove(); };
}

// ===================================================================== lobby
export class LobbyScreen extends Screen {
  constructor(app) { super(app); this.cls = 'lobby'; }

  render() {
    this.root.innerHTML = `
      <header class="lobby-head">
        <div class="code-box"><span>ROOM CODE</span><b id="l-code"></b>
          <button class="icon-btn" id="l-copy" title="Copy invite link" aria-label="Copy invite link">${icon('copy')}</button></div>
        <div class="lobby-title"><h2 id="l-mode"></h2><p id="l-desc"></p></div>
        <button class="btn ghost" id="l-settings">${icon('gear')}</button>
        <button class="btn danger" id="l-leave">${icon('leave')} Leave</button>
      </header>
      <div class="lobby-body">
        <div class="lobby-main">
          <div class="modes" id="l-modes"></div>
          <div class="msettings" id="l-msettings"></div>
          <div class="teams" id="l-teams"></div>
        </div>
        <aside class="chat">
          <div class="chat-log" id="l-chat"></div>
          <input id="l-chatin" maxlength="140" placeholder="Chat…" autocomplete="off" />
        </aside>
      </div>
      <footer class="lobby-foot"><div id="l-hint"></div><button class="btn primary big" id="l-start">START</button></footer>`;
    const $ = (s) => this.root.querySelector(s);
    $('#l-copy').onclick = () => {
      const url = `${location.origin}${location.pathname}#${this.app.room.code}`;
      navigator.clipboard?.writeText(url).then(() => toast('Invite link copied'), () => toast(url));
    };
    $('#l-leave').onclick = () => this.app.leaveRoom();
    $('#l-settings').onclick = () => this.app.openSettings();
    $('#l-start').onclick = () => { this.app.audio.ui(); this.app.conn.send({ t: 'start' }); };
    $('#l-chatin').onkeydown = (e) => {
      if (e.key === 'Enter' && e.target.value.trim()) { this.app.conn.send({ t: 'chat', text: e.target.value.trim() }); e.target.value = ''; }
    };
    this.root.addEventListener('click', (e) => this.onClick(e));
    this.root.addEventListener('input', (e) => this.onInput(e));
    this.root.addEventListener('change', (e) => this.onInput(e, true));
    for (const c of this.app.chatHistory) this.chat(c);
    this.update();
  }

  onClick(e) {
    const b = e.target.closest('[data-act]');
    if (!b) return;
    const room = this.app.room;
    const id = Number(b.dataset.id);
    switch (b.dataset.act) {
      case 'mode': this.app.audio.ui('tick'); this.app.conn.send({ t: 'mode', mode: b.dataset.mode }); break;
      case 'team': this.app.conn.send({ t: 'team', team: Number(b.dataset.team) }); break;
      case 'move': this.app.conn.send({ t: 'move', id, team: Number(b.dataset.team) }); break;
      case 'kick': {
        const p = room?.players.find((q) => q.id === id);
        if (p?.bot || confirm('Kick this player?')) this.app.conn.send({ t: 'kick', id });
        break;
      }
      case 'addbot': this.app.audio.ui('tick'); this.app.conn.send({ t: 'addbot', team: Number(b.dataset.team) }); break;
      case 'fillbots': this.app.audio.ui(); this.app.conn.send({ t: 'fillbots' }); break;
      case 'clearbots': this.app.conn.send({ t: 'clearbots' }); break;
      case 'botdiff': this.app.audio.ui('tick'); this.app.conn.send({ t: 'botdiff', d: b.dataset.d }); break;
      case 'host': this.app.conn.send({ t: 'host', id }); break;
      case 'shuffle': this.app.conn.send({ t: 'shuffle' }); break;
    }
    void room;
  }

  onInput(e, commit = false) {
    const t = e.target;
    if (!t.dataset.set) return;
    const room = this.app.room;
    const settings = { ...room.settings };
    const k = t.dataset.set;
    settings[k] = t.type === 'checkbox' ? t.checked : Number(t.value);
    const out = t.parentElement.querySelector('output');
    if (out) out.textContent = t.value;
    if (commit || t.type === 'checkbox' || t.tagName === 'SELECT') this.app.conn.send({ t: 'mode', settings });
  }

  update() {
    const room = this.app.room;
    if (!room || !this.root) return;
    const me = this.app.conn.id;
    const isHost = room.host === me;
    const mode = MODES[room.mode];
    const teamMode = isTeamMode(room.mode, room.settings);
    const $ = (s) => this.root.querySelector(s);
    $('#l-code').textContent = room.code;
    $('#l-mode').innerHTML = `${icon(room.mode)} ${esc(mode.name)}`;
    $('#l-desc').textContent = mode.desc;

    // mode cards
    const modesHtml = MODE_IDS.map((id) => `<button class="mode-card ${id === room.mode ? 'on' : ''}" data-act="mode" data-mode="${id}" ${isHost ? '' : 'disabled'}>
      ${icon(id)}<b>${MODES[id].name}</b><small>${MODES[id].maps.length > 1 ? 'Random map' : esc(MAP_INFO[MODES[id].maps[0]].name)}</small></button>`).join('');
    if (this.lastModes !== modesHtml) { this.lastModes = modesHtml; $('#l-modes').innerHTML = modesHtml; }

    // host settings
    const sets = Object.entries(mode.settings);
    let sh = '';
    for (const [k, d] of sets) {
      const v = room.settings[k] ?? d.def;
      if (d.type === 'bool') sh += `<label class="mset"><span>${esc(d.label)}</span><input type="checkbox" data-set="${k}" ${v ? 'checked' : ''} ${isHost ? '' : 'disabled'} /></label>`;
      else sh += `<label class="mset"><span>${esc(d.label)}</span><input type="range" min="${d.min}" max="${d.max}" step="${d.step}" value="${v}" data-set="${k}" ${isHost ? '' : 'disabled'} /><output>${v}</output></label>`;
    }
    if (room.mode === 'hideseek') {
      const opts = room.players.map((p) => `<option value="${p.id}" ${room.settings.seeker === p.id ? 'selected' : ''}>${esc(p.name)}</option>`).join('');
      sh += `<label class="mset"><span>Seeker</span><select data-set="seeker" ${isHost ? '' : 'disabled'}><option value="0">Random</option>${opts}</select></label>`;
    }
    const active = document.activeElement;
    if (this.lastSets !== sh && !(active && active.dataset?.set)) { this.lastSets = sh; $('#l-msettings').innerHTML = sh; }
    $('#l-msettings').classList.toggle('empty', !sh);

    // teams
    const card = (p) => {
      const ch = p.id === room.host ? `<span class="crown" title="Host">${icon('crown')}</span>` : '';
      const tools = isHost && p.id !== me ? `<span class="ptools">
        ${teamMode ? `<button class="icon-btn" data-act="move" data-id="${p.id}" data-team="${p.team === TEAM.A ? TEAM.B : TEAM.A}" title="Move to other team">${icon('swap')}</button>` : ''}
        ${p.bot ? '' : `<button class="icon-btn" data-act="host" data-id="${p.id}" title="Make host">${icon('crown')}</button>`}
        <button class="icon-btn danger" data-act="kick" data-id="${p.id}" title="${p.bot ? 'Remove bot' : 'Kick'}">${icon('kick')}</button></span>` : '';
      return `<div class="pcard ${p.id === me ? 'me' : ''} ${p.connected ? '' : 'off'} ${p.bot ? 'bot' : ''}">${ch}<b>${esc(p.name)}</b>${p.id === me ? '<em>you</em>' : ''}${p.bot ? '<em class="bot-tag">AI</em>' : ''}${tools}</div>`;
    };
    const openSlot = (team) => (isHost
      ? `<button class="pcard empty add" data-act="addbot" data-team="${team}" title="Add an AI bot here">+ Add bot</button>`
      : '<div class="pcard empty">Open slot</div>');
    let th = '';
    if (teamMode) {
      for (const t of [TEAM.A, TEAM.B]) {
        const list = room.players.filter((p) => p.team === t);
        const mine = room.players.find((p) => p.id === me)?.team === t;
        const slots = Array.from({ length: TEAM_SIZE - list.length }, () => openSlot(t)).join('');
        th += `<div class="team" style="--tc:${TEAM_COLORS[t]}"><div class="team-head"><b>${TEAM_NAMES[t]}</b><span>${list.length}/${TEAM_SIZE}</span>
          ${mine ? '' : `<button class="btn small" data-act="team" data-team="${t}" ${list.length >= TEAM_SIZE ? 'disabled' : ''}>Join</button>`}</div>${list.map(card).join('')}${slots}</div>`;
      }
      const loose = room.players.filter((p) => p.team === TEAM.NONE);
      if (loose.length) th += `<div class="team loose"><div class="team-head"><b>UNASSIGNED</b></div>${loose.map(card).join('')}</div>`;
      if (isHost) th += `<button class="btn small shuffle" data-act="shuffle">${icon('dice')} Shuffle teams</button>`;
    } else {
      const free = Math.max(0, 6 - room.players.length);
      th = `<div class="team solo" style="--tc:#e5e7eb"><div class="team-head"><b>PLAYERS</b><span>${room.players.length}/6</span></div>${room.players.map(card).join('')}${Array.from({ length: free }, () => openSlot(TEAM.NONE)).join('')}</div>`;
    }
    // AI bot controls (host only)
    if (isHost) {
      const nBots = room.players.filter((p) => p.bot).length;
      const diff = room.botDiff || 'normal';
      th += `<div class="botbar"><span class="botbar-label">${icon('bot')} AI BOTS</span>
        <div class="seg">${['easy', 'normal', 'hard'].map((d) => `<button class="${d === diff ? 'on' : ''}" data-act="botdiff" data-d="${d}">${d.toUpperCase()}</button>`).join('')}</div>
        <button class="btn small" data-act="fillbots" ${room.players.length >= 6 ? 'disabled' : ''}>Fill empty slots</button>
        ${nBots ? `<button class="btn small ghost" data-act="clearbots">Remove bots (${nBots})</button>` : ''}</div>`;
    }
    if (this.lastTeams !== th) { this.lastTeams = th; $('#l-teams').innerHTML = th; }

    // footer
    const min = room.mode === 'hideseek' || room.mode === 'prophunt' ? 2 : 1;
    const enough = room.players.filter((p) => p.connected).length >= min;
    $('#l-start').hidden = !isHost;
    $('#l-start').disabled = !enough;
    $('#l-hint').textContent = isHost ? (enough ? 'Share the code — friends join with it, or fill the empty slots with AI bots. Press START when ready.' : `${mode.name} needs at least ${min} players — add a bot or invite a friend.`) : 'Waiting for the host to start…';
  }

  chat(entry) {
    const log = this.root?.querySelector('#l-chat');
    if (!log) return;
    const d = document.createElement('div');
    d.className = 'cl';
    d.innerHTML = entry.s ? `<em>${esc(entry.text)}</em>` : `<b style="color:${TEAM_COLORS[entry.team] || '#e5e7eb'}">${esc(entry.name)}</b> ${esc(entry.text)}`;
    log.append(d);
    log.scrollTop = log.scrollHeight;
  }
}

// ===================================================================== map carousel
export class CarouselScreen extends Screen {
  constructor(app) { super(app); this.cls = 'carousel'; }

  render() {
    const room = this.app.room;
    const pool = MODES[room.mode].maps;
    this.single = pool.length === 1;
    const rand = mulberry32(room.rollSeed || 1);
    const N = this.single ? 1 : 36;
    this.landIndex = N - 4 < 0 ? 0 : N - 4;
    const cards = [];
    for (let i = 0; i < N; i++) cards.push(i === this.landIndex ? room.mapId : pool[Math.floor(rand() * pool.length)]);
    if (!this.single) for (let i = 0; i < 4; i++) cards.push(pool[Math.floor(rand() * pool.length)]);
    this.root.innerHTML = `
      <div class="roll-title"><span>${icon(room.mode)} ${esc(MODES[room.mode].name)}</span><h2>${this.single ? 'MAP' : 'ROLLING MAP'}</h2></div>
      <div class="roll-window"><div class="roll-marker"></div><div class="roll-strip">${cards.map((id, i) => `
        <div class="map-card" data-i="${i}" style="--mc:${MAP_INFO[id].color}"><img alt="" src="${mapThumb(id)}" /><b>${esc(MAP_INFO[id].name)}</b><small>${esc(MAP_INFO[id].blurb)}</small></div>`).join('')}</div></div>
      <div class="roll-result"></div>`;
    this.strip = this.root.querySelector('.roll-strip');
    this.start = performance.now();
    this.duration = Math.max(1.2, (room.timer || 5) - 1.1) * 1000;
    this.lastIdx = -1;
    this.landed = false;
  }

  frame() {
    if (!this.strip) return;
    const cardW = 260 + 16;
    const t = Math.min(1, (performance.now() - this.start) / this.duration);
    const e = this.single ? 1 : 1 - Math.pow(1 - t, 4);
    const target = this.landIndex * cardW + 130;
    const x = target * e;
    this.strip.style.transform = `translateX(${-x}px)`;
    const idx = Math.floor(x / cardW);
    if (idx !== this.lastIdx && !this.landed) { this.lastIdx = idx; if (!this.single) this.app.audio.ui('tick'); }
    if (t >= 1 && !this.landed) {
      this.landed = true;
      this.app.audio.ui('thunk');
      this.root.querySelector(`.map-card[data-i="${this.landIndex}"]`)?.classList.add('win');
      const id = this.app.room.mapId;
      this.root.querySelector('.roll-result').innerHTML = `<b style="color:${MAP_INFO[id].color}">${esc(MAP_INFO[id].name)}</b>`;
    }
  }
}

// ===================================================================== character + loadout select
function statBars(w) {
  const dps = (w.damage * w.pellets) / fireInterval(w);
  const bars = [
    ['DAMAGE', Math.min(1, (w.damage * w.pellets) / 120)],
    ['FIRE RATE', Math.min(1, w.rpm / 1100)],
    ['RANGE', Math.min(1, w.falloff[1] / 120)],
    ['CONTROL', Math.max(0.05, 1 - w.kick / 0.06)],
    ['MOBILITY', Math.min(1, (w.moveMult - 0.8) / 0.3)],
  ];
  return `<div class="stats">${bars.map(([n, v]) => `<div class="stat"><span>${n}</span><i><b style="width:${(v * 100).toFixed(0)}%"></b></i></div>`).join('')}
    <div class="stat-line">${w.mag > 0 ? `${w.mag} rounds` : ''} · ${w.fire.toUpperCase()} · ~${Math.round(dps)} dps</div></div>`;
}

/** Loadout editor (weapon tabs, attachments, gadget) shared by match select and the menu's agent editor. */
function loadoutPanel(c, lo, tab) {
  let lh;
  const weaponRow = (slot, list, cur) => list.map((id) => `<button class="wcard ${cur === id ? 'on' : ''}" data-act="${slot}" data-v="${id}">
    <img alt="" src="${weaponThumb(id)}" /><b>${WEAPONS[id].name}</b><small>${WEAPONS[id].type}</small></button>`).join('');
  const chips = (act, opts, cur, table) => opts.map((o) => `<button class="chip ${cur === o ? 'on' : ''}" data-act="${act}" data-v="${o}" title="${esc(table[o].desc || '')}">${esc(table[o].name)}</button>`).join('');
  if (tab === 'primary' || tab === 'secondary') {
    const isP = tab === 'primary';
    const wid = isP ? lo.primary : lo.secondary;
    const w = WEAPONS[wid];
    const sight = isP ? lo.pSight : lo.sSight;
    const muzzle = isP ? lo.pMuzzle : lo.sMuzzle;
    lh = `<div class="wrow">${weaponRow(tab, isP ? c.primaries : c.secondaries, wid)}</div>
      <div class="wbig"><img alt="" src="${weaponThumb(wid, sight, muzzle, 420, 160)}" /></div>
      ${statBars(w)}
      <div class="att"><span>SIGHT</span><div>${chips(isP ? 'pSight' : 'sSight', w.sights, sight, SIGHTS)}</div></div>
      <div class="att"><span>MUZZLE</span><div>${chips(isP ? 'pMuzzle' : 'sMuzzle', w.muzzles, muzzle, MUZZLES)}</div></div>
      <p class="att-note">${muzzle !== 'none' ? esc(MUZZLES[muzzle].desc) : 'No muzzle attachment.'}</p>`;
  } else {
    lh = `<div class="gadgets">${c.gadgets.map((g) => `<button class="gcard ${lo.gadget === g ? 'on' : ''}" data-act="gadget" data-v="${g}">${icon(g)}<b>${GADGETS[g].name}</b><small>${esc(GADGETS[g].desc || '')}</small><em>×${GADGETS[g].count}</em></button>`).join('')}</div>`;
  }
  return `<div class="lo-tabs">${['primary', 'secondary', 'gadget'].map((t) => `<button class="tab ${tab === t ? 'on' : ''}" data-act="tab" data-v="${t}">${t.toUpperCase()}</button>`).join('')}</div>` + lh;
}

/** Agent info card (name, role, bio, ability). */
function agentInfo(c) {
  return `<h2>${c.name} <small>${c.role} · ${c.hp} HP · ${Math.round(c.speed * 100)}% speed</small></h2><p class="bio">${esc(c.bio)}</p>
    <div class="ability">${icon(c.ability.id)}<div><b>${c.ability.name} <kbd>Q</kbd></b><span>${esc(c.ability.desc)}</span><small>Cooldown ${c.ability.cooldown}s${c.ability.charges > 1 ? ` · ${c.ability.charges} charges` : ''}</small></div></div>`;
}

/**
 * Main-menu agent editor: browse every agent and set up their loadouts ahead of time.
 * Saved to settings, so the agent's loadout is ready in the next match; the last agent you
 * looked at here becomes your main and is auto-picked in character select.
 */
export function agentsModal(app, startChar) {
  const s = app.settings;
  let charId = CHARACTER_IDS.includes(startChar) ? startChar : (s.lastChar || CHARACTER_IDS[0]);
  let tab = 'primary';
  const wrap = document.createElement('div');
  wrap.className = 'modal-wrap agents-wrap';
  wrap.innerHTML = `<div class="screen select agents-edit">
    <header class="sel-head">
      <div class="sel-mode">${icon('users')} <b>AGENTS</b> · set up loadouts before you play</div>
      <div></div>
      <div class="sel-team"><button class="icon-btn" data-close aria-label="Close">✕</button></div>
    </header>
    <div class="sel-body">
      <div class="sel-chars" id="a-chars"></div>
      <div class="sel-stage"><div class="stage" id="a-stage"></div><div class="sel-info" id="a-info"></div></div>
      <div class="sel-loadout" id="a-loadout"></div>
    </div>
    <footer class="sel-foot"><p class="agents-note" id="a-note"></p>
      <div class="agents-btns"><button class="btn ghost" id="a-reset">Reset loadout</button><button class="btn primary big" data-close>DONE</button></div></footer>
  </div>`;
  document.body.append(wrap);
  const $ = (q) => wrap.querySelector(q);
  const stage = new CharacterStage($('#a-stage'));
  const loFor = (id) => sanitizeLoadout(id, s.loadouts[id] || defaultLoadout(id));
  const save = () => saveSettings(s);
  const draw = () => {
    const c = CHARACTERS[charId];
    const lo = loFor(charId);
    $('#a-chars').innerHTML = CHARACTER_IDS.map((id) => {
      const ch = CHARACTERS[id];
      const custom = !!s.loadouts[id];
      return `<button class="char-card ${id === charId ? 'on' : ''}" data-act="char" data-v="${id}" style="--ac:#${ch.look.body.toString(16).padStart(6, '0')}">
        <img alt="" src="${charThumb(id, 0)}" /><b>${ch.name}</b><small>${s.lastChar === id ? '★ MAIN' : custom ? 'custom loadout' : ch.role}</small></button>`;
    }).join('');
    $('#a-info').innerHTML = agentInfo(c);
    $('#a-loadout').innerHTML = loadoutPanel(c, lo, tab);
    $('#a-note').innerHTML = `<b>${esc(c.name)}</b> is your main: picked for you in character select, with this loadout ready. Changes save automatically.`;
    stage.set(charId, 0, lo.primary);
  };
  const setLo = (patch) => {
    s.loadouts[charId] = sanitizeLoadout(charId, { ...loFor(charId), ...patch });
    save();
    app.audio.ui('tick');
    draw();
  };
  wrap.addEventListener('click', (e) => {
    if (e.target === wrap || e.target.closest('[data-close]')) { close(); return; }
    if (e.target.closest('#a-reset')) { delete s.loadouts[charId]; save(); app.audio.ui('tick'); draw(); return; }
    const b = e.target.closest('[data-act]');
    if (!b) return;
    const v = b.dataset.v;
    switch (b.dataset.act) {
      case 'char': charId = v; s.lastChar = v; save(); app.audio.ui('tick'); draw(); break;
      case 'tab': tab = v; app.audio.ui('tick'); draw(); break;
      case 'primary': setLo({ primary: v, pSight: null, pMuzzle: 'none' }); break;
      case 'secondary': setLo({ secondary: v, sSight: null, sMuzzle: 'none' }); break;
      case 'pSight': case 'sSight': case 'pMuzzle': case 'sMuzzle': case 'gadget': setLo({ [b.dataset.act]: v }); break;
    }
  });
  const onKey = (e) => { if (e.key === 'Escape') close(); };
  window.addEventListener('keydown', onKey);
  let raf = 0, last = performance.now();
  const loop = (t) => { stage.render(Math.min(0.05, (t - last) / 1000)); last = t; raf = requestAnimationFrame(loop); };
  raf = requestAnimationFrame(loop);
  function close() {
    cancelAnimationFrame(raf);
    window.removeEventListener('keydown', onKey);
    stage.dispose();
    wrap.remove();
    if (app.screen instanceof MenuScreen) app.screen.render(); // refresh the ★ MAIN badge
  }
  s.lastChar = charId;
  save();
  draw();
}

export class SelectScreen extends Screen {
  constructor(app) { super(app); this.cls = 'select'; this.slotTab = 'primary'; }

  myMember() { return this.app.room.players.find((p) => p.id === this.app.conn.id); }

  render() {
    const room = this.app.room;
    this.mode = MODES[room.mode];
    this.root.innerHTML = `
      <header class="sel-head">
        <div class="sel-mode">${icon(room.mode)} ${esc(this.mode.name)} · <b>${esc(MAP_INFO[room.mapId]?.name || '')}</b></div>
        <div class="sel-timer" id="s-timer">30</div>
        <div class="sel-team" id="s-team"></div>
      </header>
      <div class="sel-body">
        <div class="sel-chars" id="s-chars"></div>
        <div class="sel-stage"><div class="stage" id="s-stage"></div><div class="sel-info" id="s-info"></div></div>
        <div class="sel-loadout" id="s-loadout"></div>
      </div>
      <footer class="sel-foot"><div class="mates" id="s-mates"></div><button class="btn primary big" id="s-ready">READY</button></footer>`;
    this.stage = new CharacterStage(this.root.querySelector('#s-stage'));
    this.root.addEventListener('click', (e) => this.onClick(e));
    this.root.querySelector('#s-ready').onclick = () => {
      const me = this.myMember();
      if (!me?.char) return toast('Pick a character first', 'err');
      this.app.audio.ui(me.ready ? 'tick' : 'go');
      this.app.conn.send({ t: 'ready', ready: !me.ready });
    };
    this.timerBase = performance.now();
    this.timerVal = room.timer;
    this.update();
    // auto-pick last used character if nothing is chosen yet
    const me = this.myMember();
    if (me && !me.char && this.app.settings.lastChar) setTimeout(() => this.pick(this.app.settings.lastChar, true), 150);
  }

  loadoutFor(charId) {
    const saved = this.app.settings.loadouts[charId];
    return sanitizeLoadout(charId, saved || defaultLoadout(charId));
  }

  pick(charId, silent = false) {
    const room = this.app.room;
    const me = this.myMember();
    if (!me || me.char === charId) return;
    if (this.taken(charId)) { if (!silent) toast(`${CHARACTERS[charId].name} is taken by a teammate`, 'err'); return; }
    this.app.settings.lastChar = charId;
    saveSettings(this.app.settings);
    if (!silent) this.app.audio.ui('tick');
    this.app.conn.send({ t: 'char', char: charId, loadout: this.loadoutFor(charId) });
    void room;
  }

  taken(charId) {
    const room = this.app.room;
    const me = this.myMember();
    if (!isTeamMode(room.mode, room.settings) || room.mode === 'hideseek') return false;
    return room.players.some((p) => p.id !== me?.id && p.team === me?.team && p.char === charId && !p.spectator);
  }

  setLoadout(patch) {
    const me = this.myMember();
    if (!me?.char) return;
    const lo = sanitizeLoadout(me.char, { ...(me.lo || this.loadoutFor(me.char)), ...patch });
    // weapon change resets attachments to that gun's defaults when invalid
    this.app.settings.loadouts[me.char] = lo;
    saveSettings(this.app.settings);
    me.lo = lo;
    this.app.conn.send({ t: 'loadout', loadout: lo });
    this.app.audio.ui('tick');
    this.update(true);
  }

  onClick(e) {
    const b = e.target.closest('[data-act]');
    if (!b) return;
    const v = b.dataset.v;
    switch (b.dataset.act) {
      case 'char': this.pick(v); break;
      case 'tab': this.slotTab = v; this.update(true); this.app.audio.ui('tick'); break;
      case 'primary': this.setLoadout({ primary: v, pSight: null, pMuzzle: 'none' }); break;
      case 'secondary': this.setLoadout({ secondary: v, sSight: null, sMuzzle: 'none' }); break;
      case 'pSight': case 'sSight': case 'pMuzzle': case 'sMuzzle': case 'gadget': this.setLoadout({ [b.dataset.act]: v }); break;
    }
  }

  update(force = false) {
    const room = this.app.room;
    if (!room || !this.root) return;
    if (room.timer !== this.lastTimerMsg) { this.lastTimerMsg = room.timer; this.timerBase = performance.now(); this.timerVal = room.timer; }
    const me = this.myMember();
    const teamMode = isTeamMode(room.mode, room.settings);
    const $ = (s) => this.root.querySelector(s);
    $('#s-team').innerHTML = teamMode && me ? `<span style="color:${TEAM_COLORS[me.team]}">TEAM ${TEAM_NAMES[me.team]}</span>` : '';

    // character grid
    const ch = CHARACTER_IDS.map((id) => {
      const c = CHARACTERS[id];
      const taken = this.taken(id);
      const by = taken ? room.players.find((p) => p.char === id && p.team === me?.team && p.id !== me?.id) : null;
      return `<button class="char-card ${me?.char === id ? 'on' : ''} ${taken ? 'taken' : ''}" data-act="char" data-v="${id}" style="--ac:#${c.look.body.toString(16).padStart(6, '0')}">
        <img alt="" src="${charThumb(id, me?.team === TEAM.B ? 1 : 0)}" /><b>${c.name}</b><small>${taken ? esc(by?.name || 'taken') : c.role}</small></button>`;
    }).join('');
    if (force || this.lastChars !== ch) { this.lastChars = ch; $('#s-chars').innerHTML = ch; }

    // info + stage
    const charId = me?.char;
    const c = charId ? CHARACTERS[charId] : null;
    const lo = charId ? (me.lo || this.loadoutFor(charId)) : null;
    this.stage.set(charId, me?.team === TEAM.B ? 1 : 0, this.mode.loadout && lo ? lo.primary : room.mode === 'range' ? 'laser' : null);
    const info = c ? agentInfo(c)
      : '<h2>Pick your agent</h2><p class="bio">Each agent has a unique ability and their own weapon pool.</p>';
    if (force || this.lastInfo !== info) { this.lastInfo = info; $('#s-info').innerHTML = info; }

    // loadout
    let lh = '';
    if (!this.mode.loadout) {
      lh = `<div class="lo-note">${room.mode === 'range' ? '<h3>LASER BLASTER</h3><p>Everyone uses the same laser. Pick a character for looks — aim is all that matters.</p>'
        : '<h3>FIXED KITS</h3><p>The seeker gets a red-dot pistol and a flashlight. Hiders get no weapon but keep their mobility ability.</p>'}</div>`;
    } else if (c && lo) {
      lh = loadoutPanel(c, lo, this.slotTab);
    } else lh = '<div class="lo-note"><p>Choose a character to build a loadout.</p></div>';
    if (force || this.lastLo !== lh) { this.lastLo = lh; $('#s-loadout').innerHTML = lh; }

    // teammates / all players
    const mates = room.players.filter((p) => !p.spectator && (!teamMode || p.team === me?.team));
    const mh = mates.map((p) => `<div class="mate ${p.ready ? 'ready' : ''}">${p.char ? `<img alt="" src="${charThumb(p.char, p.team === TEAM.B ? 1 : 0, 96, 96)}" />` : '<div class="noimg">?</div>'}
      <b>${esc(p.name)}</b><small>${p.char ? CHARACTERS[p.char].name : 'choosing…'}</small>${p.ready ? `<i>${icon('check')}</i>` : ''}</div>`).join('');
    if (this.lastMates !== mh) { this.lastMates = mh; $('#s-mates').innerHTML = mh; }
    const rb = $('#s-ready');
    rb.textContent = me?.ready ? 'READY ✓' : 'READY';
    rb.classList.toggle('on', !!me?.ready);
  }

  frame(dt) {
    if (!this.root) return;
    const left = Math.max(0, this.timerVal - (performance.now() - this.timerBase) / 1000);
    const el = this.root.querySelector('#s-timer');
    const txt = String(Math.ceil(left));
    if (el.textContent !== txt) {
      el.textContent = txt;
      el.classList.toggle('urgent', left <= 5);
      if (left <= 5 && left > 0) this.app.audio.ui('count');
    }
    this.stage.render(dt);
  }

  unmount() { this.stage?.dispose(); super.unmount(); }
}

// ===================================================================== loading
export class LoadingScreen extends Screen {
  constructor(app) { super(app); this.cls = 'loading'; }
  render() {
    const room = this.app.room;
    this.root.innerHTML = `<div class="load-card"><div class="spinner"></div><h2>${esc(MAP_INFO[room.mapId]?.name || 'Loading')}</h2>
      <p>${esc(MODES[room.mode].name)}</p><div class="load-list" id="ld-list"></div><p class="tip">${tip()}</p></div>`;
    this.update();
  }
  update() {
    const room = this.app.room;
    const el = this.root?.querySelector('#ld-list');
    if (!el || !room) return;
    el.innerHTML = room.players.filter((p) => !p.spectator).map((p) => `<span class="${p.loaded ? 'ok' : ''}">${esc(p.name)}</span>`).join('');
  }
}

const TIPS = [
  'Sliding (C while sprinting with Shift) keeps your momentum — great for peeking.',
  'A compensator tames recoil, but costs 10% damage.',
  'Suppressed shots stay off the enemy minimap.',
  'Cook a grenade by holding G — it explodes after 3 seconds.',
  'Stuns blind harder when you are looking at them.',
  'In Relic Rush, everyone drops all their coins on death — grab them within 30 seconds before they vanish.',
  'Stay out of fights for 7 seconds and your health regenerates.',
  'Press E under a zipline cable to ride it — Space jumps off mid-ride.',
  'Glowing rings are jump pads: the chevrons show where they throw you.',
  'Shoot the red barrels when enemies stand next to them.',
  'Close a door behind you with E — doors stop bullets.',
  'Prop Hunt: hunters lose 10 HP for every decoy prop they shoot.',
  'Headshots deal double damage. The Longshot one-taps to the head.',
  'Warden\'s barrier blocks bullets from the enemy side only.',
];
function tip() { return 'TIP · ' + TIPS[Math.floor(Math.random() * TIPS.length)]; }

// ===================================================================== results
export class ResultsScreen extends Screen {
  constructor(app) { super(app); this.cls = 'results'; }

  render() {
    const room = this.app.room;
    const res = room.results || this.app.lastResults;
    if (!res) { this.root.innerHTML = '<div class="res-wait">Results…</div>'; return; }
    const me = this.app.conn.id;
    const players = [...res.players].sort((a, b) => (b.score - a.score) || (b.k - a.k));
    const mvp = players.find((p) => p.id === res.mvp);
    let title = 'MATCH OVER', color = '#fff';
    if (res.roles) { title = res.winnerLabel ? `${res.winnerLabel} WIN` : title; color = res.winner === TEAM.A ? '#f43f5e' : '#22d3ee'; }
    else if (res.teamMode) {
      if (res.winner === -1 || res.winner === null) title = 'DRAW';
      else { title = `${TEAM_NAMES[res.winner]} WINS`; color = TEAM_COLORS[res.winner]; }
    } else if (res.ffa || !res.teamMode) {
      const w = players[0];
      if (w) { title = w.id === me ? 'VICTORY' : `${w.name} WINS`; color = w.id === me ? '#4ade80' : '#fde047'; }
    }
    const score = Array.isArray(res.score) ? `<div class="res-score"><b style="color:${TEAM_COLORS[0]}">${res.score[0]}</b><span>–</span><b style="color:${TEAM_COLORS[1]}">${res.score[1]}</b></div>` : '';
    const row = (p, i) => `<tr class="${p.id === me ? 'me' : ''}"><td>${i + 1}</td><td><img alt="" src="${charThumb(p.char, p.team === TEAM.B ? 1 : 0, 64, 64)}" /></td>
      <td style="color:${res.teamMode ? TEAM_COLORS[p.team] : '#e5e7eb'}">${esc(p.name)}${p.role ? ` <em>${esc(p.role)}</em>` : ''}</td>
      <td>${p.score}</td><td>${p.k}</td><td>${p.d}</td><td>${p.a}</td><td>${p.dmg}</td><td>${p.hs}</td></tr>`;
    const isHost = room.host === me;
    this.root.innerHTML = `
      <div class="res-head"><h1 style="color:${color}">${esc(title)}</h1>${score}<p>${esc(res.message || '')}</p></div>
      <div class="res-body">
        ${mvp ? `<div class="mvp"><span>MVP</span><img alt="" src="${charThumb(mvp.char, mvp.team === TEAM.B ? 1 : 0, 220, 220)}" /><b>${esc(mvp.name)}</b>
          <small>${mvp.k} kills · ${mvp.dmg} damage · ${mvp.score} pts</small></div>` : ''}
        <table class="res-table"><tr><th>#</th><th></th><th>PLAYER</th><th>SCORE</th><th>K</th><th>D</th><th>A</th><th>DMG</th><th>HS</th></tr>${players.map(row).join('')}</table>
      </div>
      <footer class="res-foot"><span id="r-timer"></span>${isHost ? '<button class="btn primary big" id="r-lobby">BACK TO LOBBY</button>' : '<span>Waiting for the host…</span>'}
        <button class="btn danger" id="r-leave">${icon('leave')} Leave</button></footer>`;
    this.root.querySelector('#r-lobby')?.addEventListener('click', () => this.app.conn.send({ t: 'lobby' }));
    this.root.querySelector('#r-leave').onclick = () => this.app.leaveRoom();
    this.timerBase = performance.now();
    this.timerVal = room.timer;
  }

  update() {
    const room = this.app.room;
    if (room?.results && !this.rendered) { this.rendered = true; this.render(); }
  }

  frame() {
    const el = this.root?.querySelector('#r-timer');
    if (el && this.timerVal) el.textContent = `Back to lobby in ${fmtTime(this.timerVal - (performance.now() - this.timerBase) / 1000)}`;
  }
}

export { SELECT_TIME };
