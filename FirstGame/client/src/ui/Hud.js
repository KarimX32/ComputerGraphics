// In-match HUD (DOM overlay): crosshair, health, ammo, ability/gadget, killfeed, banners,
// mode bar, minimap, scoreboard, chat, death/spectate panel, nameplates and pause menu.
import { icon } from './icons.js';
import { TEAM_COLORS, TEAM_NAMES } from '../../../shared/constants.js';
import { WEAPONS } from '../../../shared/data/weapons.js';
import { GADGETS } from '../../../shared/data/gadgets.js';
import { CHARACTERS } from '../../../shared/data/characters.js';
import { esc } from './dom.js';

const KILL_WEAPON = { void: 'fell', water: 'drowned', barrel: 'barrel', grenade: 'frag', claymore: 'claymore', slug: 'shock slug', stun: 'stun' };

export class Hud {
  constructor(root, settings) {
    this.root = root;
    this.settings = settings;
    this.cache = new Map();
    root.innerHTML = `
      <div class="h-top"><div id="h-mode"></div></div>
      <div id="h-minimap"><canvas width="200" height="200"></canvas></div>
      <div id="h-feed"></div>
      <div id="h-cross"></div>
      <div id="h-hit"><i></i><i></i><i></i><i></i></div>
      <div id="h-banner"><div class="b-title"></div><div class="b-sub"></div></div>
      <div id="h-hint"></div>
      <div id="h-progress"><div class="p-bar"></div><div class="p-label">EXTRACTING</div></div>
      <div id="h-status"></div>
      <div class="h-bl">
        <div class="h-hp"><span class="h-hp-icon">${icon('heart')}</span><span id="h-hpnum">100</span>
          <div class="h-hpbar"><div id="h-hpfill"></div><div id="h-hpghost"></div></div></div>
        <div id="h-extra"></div>
      </div>
      <div class="h-bc">
        <div class="h-skill" id="h-ability"><div class="sk-icon"></div><svg class="sk-ring" viewBox="0 0 40 40"><circle cx="20" cy="20" r="18"/></svg><div class="sk-key">Q</div><div class="sk-count"></div></div>
        <div class="h-skill" id="h-gadget"><div class="sk-icon"></div><svg class="sk-ring" viewBox="0 0 40 40"><circle cx="20" cy="20" r="18"/></svg><div class="sk-key">G</div><div class="sk-count"></div></div>
      </div>
      <div class="h-br">
        <div id="h-wname"></div>
        <div class="h-ammo"><span id="h-mag">30</span><span class="h-res">/<span id="h-res">90</span></span></div>
        <div id="h-reload"><div></div></div>
        <div id="h-slots"></div>
      </div>
      <div id="h-dmgdirs"></div>
      <div id="h-plates"></div>
      <div id="h-pop"></div>
      <div id="h-death" class="hidden"></div>
      <div id="h-black" class="hidden"><div class="bk-title"></div><div class="bk-time"></div></div>
      <div id="h-score" class="hidden"></div>
      <div id="h-chat"><div class="c-log"></div><input maxlength="140" placeholder="Say something… (Enter)" /></div>
      <div id="h-pause" class="hidden"></div>
      <div id="h-fps"></div>`;
    this.el = (id) => root.querySelector(id);
    this.cross = this.el('#h-cross');
    this.hit = this.el('#h-hit');
    this.banner = this.el('#h-banner');
    this.feed = this.el('#h-feed');
    this.minimap = this.el('#h-minimap canvas');
    this.plates = this.el('#h-plates');
    this.chatLog = this.el('#h-chat .c-log');
    this.chatInput = this.el('#h-chat input');
    this.plateEls = new Map();
    this.bannerT = 0;
    this.hitT = 0;
    this.ghostHp = 1;
    this.buildCrosshair();
  }

  set(id, prop, value) {
    const key = id + '.' + prop;
    if (this.cache.get(key) === value) return;
    this.cache.set(key, value);
    const el = this.el(id);
    if (!el) return;
    if (prop === 'text') el.textContent = value;
    else if (prop === 'html') el.innerHTML = value;
    else if (prop === 'class') el.className = value;
    else if (prop.startsWith('style.')) el.style[prop.slice(6)] = value;
    else if (prop === 'hidden') el.classList.toggle('hidden', !!value);
  }

  show(on) { this.root.classList.toggle('hidden', !on); }

  buildCrosshair() {
    const c = this.settings.crosshair;
    this.cross.innerHTML = c.style === 'dot' ? '<b class="dot"></b>' : `<i class="l"></i><i class="r"></i><i class="t"></i><i class="b"></i>${c.dot ? '<b class="dot"></b>' : ''}${c.style === 'circle' ? '<u></u>' : ''}`;
    this.cross.style.setProperty('--cc', c.color);
    this.cross.style.setProperty('--cs', c.size + 'px');
    this.cross.style.setProperty('--ct', c.thick + 'px');
    this.crossGap = c.gap;
  }

  crosshair(visible, spreadPx) {
    this.set('#h-cross', 'style.opacity', visible ? '1' : '0');
    const g = Math.round(this.crossGap + spreadPx);
    if (this.lastGap !== g) { this.lastGap = g; this.cross.style.setProperty('--cg', g + 'px'); }
  }

  hitmarker(head, kill) {
    this.hit.className = 'show' + (head ? ' head' : '') + (kill ? ' kill' : '');
    void this.hit.offsetWidth;
    this.hit.classList.add('anim');
    clearTimeout(this.hitTimer);
    this.hitTimer = setTimeout(() => { this.hit.className = ''; }, kill ? 420 : 220);
  }

  health(hp, max, prot) {
    this.set('#h-hpnum', 'text', String(Math.max(0, Math.ceil(hp))));
    const f = Math.max(0, Math.min(1, hp / max));
    this.set('#h-hpfill', 'style.width', (f * 100).toFixed(1) + '%');
    this.ghostHp += (f - this.ghostHp) * 0.06;
    if (this.ghostHp < f) this.ghostHp = f;
    this.set('#h-hpghost', 'style.width', (this.ghostHp * 100).toFixed(1) + '%');
    this.set('#h-hpfill', 'class', f < 0.35 ? 'low' : '');
    this.set('#h-status', 'text', prot > 0 ? `SPAWN PROTECTION ${prot.toFixed(1)}s` : '');
  }

  extra(html) { this.set('#h-extra', 'html', html); }

  weapon(ws, slots, cur) {
    if (!ws) {
      this.set('.h-br', 'hidden', true);
      return;
    }
    this.set('.h-br', 'hidden', false);
    const w = WEAPONS[ws.id];
    this.set('#h-wname', 'text', w.name.toUpperCase());
    if (w.mag <= 0) { this.set('#h-mag', 'text', '—'); this.set('.h-res', 'hidden', true); }
    else if (w.infinite) { this.set('#h-mag', 'text', String(ws.ammo)); this.set('#h-res', 'text', '∞'); this.set('.h-res', 'hidden', false); }
    else {
      this.set('#h-mag', 'text', String(ws.ammo));
      this.set('#h-res', 'text', String(ws.reserve));
      this.set('.h-res', 'hidden', false);
    }
    this.set('#h-mag', 'class', w.mag > 0 && ws.ammo <= Math.ceil(w.mag * 0.25) ? 'low' : '');
    const rel = ws.reloadT > 0 ? 1 - ws.reloadT / w.reload : 0;
    this.set('#h-reload', 'style.opacity', ws.reloadT > 0 ? '1' : '0');
    this.set('#h-reload div', 'style.width', (rel * 100).toFixed(0) + '%');
    const sl = slots.map((s, i) => `<span class="${i === cur ? 'on' : ''}"><b>${i + 1}</b>${esc(WEAPONS[s.id].name)}</span>`).join('');
    this.set('#h-slots', 'html', sl);
  }

  skill(id, iconName, ready, frac, count, disabled, label) {
    const el = this.el(id);
    if (!iconName) { this.set(id, 'hidden', true); return; }
    this.set(id, 'hidden', false);
    if (el.dataset.icon !== iconName) { el.dataset.icon = iconName; el.querySelector('.sk-icon').innerHTML = icon(iconName); el.title = label || ''; }
    el.classList.toggle('ready', ready && !disabled);
    el.classList.toggle('off', !!disabled);
    const circ = 113.1;
    el.querySelector('.sk-ring circle').style.strokeDashoffset = String(circ * (1 - frac));
    this.set(id + ' .sk-count', 'text', count > 1 || (count === 0 && iconName) ? String(count) : count === 1 ? '' : '');
  }

  modeBar(html) { this.set('#h-mode', 'html', html); }

  hint(text) {
    this.set('#h-hint', 'html', text || '');
    this.set('#h-hint', 'style.opacity', text ? '1' : '0');
  }

  progress(frac, label = 'EXTRACTING') {
    this.set('#h-progress', 'style.opacity', frac > 0 ? '1' : '0');
    this.set('#h-progress .p-bar', 'style.width', (frac * 100).toFixed(0) + '%');
    this.set('#h-progress .p-label', 'text', label);
  }

  showBanner(title, sub = '', color = '#fff', dur = 2.5) {
    this.banner.querySelector('.b-title').textContent = title;
    this.banner.querySelector('.b-sub').textContent = sub;
    this.banner.style.setProperty('--bc', color);
    this.banner.classList.remove('show');
    void this.banner.offsetWidth;
    this.banner.classList.add('show');
    clearTimeout(this.bannerTimer);
    this.bannerTimer = setTimeout(() => this.banner.classList.remove('show'), dur * 1000);
  }

  killfeed(a, v, w, hs, bs, mine) {
    const div = document.createElement('div');
    div.className = 'kf' + (mine ? ' mine' : '');
    const wn = KILL_WEAPON[w] || WEAPONS[w]?.name || w;
    const name = (p) => p ? `<b style="color:${p.color}">${esc(p.name)}</b>` : '';
    div.innerHTML = a
      ? `${name(a)}<span class="kf-w">${esc(wn)}${hs ? ' ' + icon('head') : ''}${bs ? ' <em>BACKSTAB</em>' : ''}</span>${name(v)}`
      : `${name(v)}<span class="kf-w">${esc(wn)}</span>`;
    this.feed.prepend(div);
    while (this.feed.children.length > 6) this.feed.lastChild.remove();
    setTimeout(() => div.classList.add('fade'), 6000);
    setTimeout(() => div.remove(), 6600);
  }

  damageDir(angle) {
    const d = document.createElement('div');
    d.className = 'dd';
    d.style.transform = `translate(-50%,-50%) rotate(${angle}rad)`;
    this.el('#h-dmgdirs').append(d);
    setTimeout(() => d.remove(), 900);
  }

  pop(text, color = '#fde047') {
    const d = document.createElement('div');
    d.className = 'pp';
    d.style.color = color;
    d.textContent = text;
    this.el('#h-pop').append(d);
    setTimeout(() => d.remove(), 900);
  }

  death(html) {
    this.set('#h-death', 'hidden', !html);
    if (html) this.set('#h-death', 'html', html);
  }

  black(on, title = '', time = '') {
    this.set('#h-black', 'hidden', !on);
    if (on) { this.set('#h-black .bk-title', 'text', title); this.set('#h-black .bk-time', 'text', time); }
  }

  fps(text) { this.set('#h-fps', 'text', text); }

  // ---------------------------------------------------------------- nameplates
  nameplates(list) {
    const seen = new Set();
    for (const p of list) {
      seen.add(p.id);
      let el = this.plateEls.get(p.id);
      if (!el) {
        el = document.createElement('div');
        el.className = 'plate';
        this.plates.append(el);
        this.plateEls.set(p.id, el);
      }
      const html = `<span style="color:${p.color}">${esc(p.name)}</span>${p.hp !== undefined ? `<i><b style="width:${Math.max(0, p.hp)}%;background:${p.color}"></b></i>` : ''}`;
      if (el._h !== html) { el._h = html; el.innerHTML = html; }
      el.style.transform = `translate(${p.x.toFixed(0)}px, ${p.y.toFixed(0)}px) translate(-50%, -100%)`;
      el.style.opacity = p.alpha.toFixed(2);
    }
    for (const [id, el] of this.plateEls) if (!seen.has(id)) { el.remove(); this.plateEls.delete(id); }
  }

  // ---------------------------------------------------------------- scoreboard
  scoreboard(on, data) {
    this.set('#h-score', 'hidden', !on);
    if (!on || !data) return;
    const { rows, teamMode, myId, title, sub, teamScores } = data;
    const row = (r) => `<tr class="${r.id === myId ? 'me' : ''}${r.dead ? ' dead' : ''}">
      <td class="sb-char" style="--tc:${r.color}">${esc(CHARACTERS[r.char]?.name || '')}</td>
      <td class="sb-name">${esc(r.name)}${r.role ? ` <em>${esc(r.role)}</em>` : ''}${r.connected === 0 ? ' <em>(offline)</em>' : ''}</td>
      <td>${r.score}</td><td>${r.k}</td><td>${r.d}</td><td>${r.a}</td><td>${r.dmg}</td><td class="sb-ping">${r.ping < 0 ? 'BOT' : r.ping}</td></tr>`;
    const head = '<tr><th></th><th>PLAYER</th><th>SCORE</th><th>K</th><th>D</th><th>A</th><th>DMG</th><th>PING</th></tr>';
    let body = '';
    if (teamMode) {
      for (const t of [0, 1]) {
        const list = rows.filter((r) => r.team === t);
        body += `<div class="sb-team" style="--tc:${TEAM_COLORS[t]}"><div class="sb-th"><span>${TEAM_NAMES[t]}</span><b>${teamScores ? teamScores[t] : ''}</b></div>
          <table>${head}${list.map(row).join('')}</table></div>`;
      }
    } else {
      body = `<div class="sb-team" style="--tc:#e5e7eb"><table>${head}${rows.map(row).join('')}</table></div>`;
    }
    this.set('#h-score', 'html', `<div class="sb-title">${esc(title)}<small>${esc(sub || '')}</small></div>${body}`);
  }

  // ---------------------------------------------------------------- chat
  chatLine(entry) {
    const d = document.createElement('div');
    d.className = 'cl';
    if (entry.s) d.innerHTML = `<em>${esc(entry.text)}</em>`;
    else d.innerHTML = `<b style="color:${TEAM_COLORS[entry.team] || '#e5e7eb'}">${esc(entry.name)}:</b> ${esc(entry.text)}`;
    this.chatLog.append(d);
    while (this.chatLog.children.length > 8) this.chatLog.firstChild.remove();
    setTimeout(() => d.classList.add('fade'), 9000);
  }

  pause(on, html = '') {
    this.set('#h-pause', 'hidden', !on);
    if (on) this.el('#h-pause').innerHTML = html;
  }
}

export function gadgetName(id) { return GADGETS[id]?.name || id; }
