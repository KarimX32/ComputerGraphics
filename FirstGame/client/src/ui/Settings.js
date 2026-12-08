// Settings modal: mouse, FOV, audio, crosshair, graphics and key bindings.
import { saveSettings, BIND_LABELS, DEFAULT_BINDS, keyLabel } from '../game/settings.js';
import { esc } from './dom.js';

const TABS = ['Gameplay', 'Crosshair', 'Audio', 'Graphics', 'Controls'];

export function openSettings(app, onClose) {
  const s = app.settings;
  const wrap = document.createElement('div');
  wrap.className = 'modal-wrap';
  wrap.innerHTML = `
    <div class="modal settings">
      <div class="modal-head"><h2>SETTINGS</h2><button class="icon-btn" data-close aria-label="Close">✕</button></div>
      <div class="tabs">${TABS.map((t, i) => `<button class="tab ${i === 0 ? 'on' : ''}" data-tab="${i}">${t}</button>`).join('')}</div>
      <div class="modal-body"></div>
      <div class="modal-foot"><button class="btn" data-reset>Reset tab</button><button class="btn primary" data-close>Done</button></div>
    </div>`;
  document.body.append(wrap);
  const body = wrap.querySelector('.modal-body');
  let tab = 0;
  let listening = null;

  const slider = (key, label, min, max, step, fmt = (v) => v) => `
    <label class="row"><span>${label}</span><input type="range" min="${min}" max="${max}" step="${step}" value="${s[key]}" data-key="${key}" /><output>${fmt(s[key])}</output></label>`;
  const toggle = (key, label) => `<label class="row"><span>${label}</span><input type="checkbox" data-key="${key}" ${s[key] ? 'checked' : ''} /></label>`;
  const chSlider = (key, label, min, max) => `
    <label class="row"><span>${label}</span><input type="range" min="${min}" max="${max}" step="1" value="${s.crosshair[key]}" data-ch="${key}" /><output>${s.crosshair[key]}</output></label>`;

  function render() {
    wrap.querySelectorAll('.tab').forEach((b, i) => b.classList.toggle('on', i === tab));
    if (tab === 0) {
      body.innerHTML = slider('sens', 'Mouse sensitivity', 0.1, 4, 0.05, (v) => Number(v).toFixed(2)) +
        slider('adsSens', 'ADS sensitivity multiplier', 0.2, 1.5, 0.05, (v) => Number(v).toFixed(2)) +
        slider('fov', 'Field of view (horizontal)', 70, 120, 1, (v) => v + '°') +
        toggle('viewBob', 'Weapon bob') + toggle('showFps', 'Show FPS / ping') +
        `<label class="row"><span>Nickname</span><input type="text" maxlength="16" value="${esc(s.name)}" data-text="name" /></label>`;
    } else if (tab === 1) {
      const c = s.crosshair;
      body.innerHTML = `
        <div class="ch-preview" style="--cc:${c.color};--cs:${c.size}px;--ct:${c.thick}px;--cg:${c.gap}px">
          ${c.style === 'dot' ? '<b class="dot"></b>' : `<i class="l"></i><i class="r"></i><i class="t"></i><i class="b"></i>${c.dot ? '<b class="dot"></b>' : ''}${c.style === 'circle' ? '<u></u>' : ''}`}
        </div>
        <label class="row"><span>Style</span><select data-ch="style">${['cross', 'circle', 'dot'].map((v) => `<option ${c.style === v ? 'selected' : ''}>${v}</option>`).join('')}</select></label>
        <label class="row"><span>Colour</span><input type="color" value="${c.color}" data-ch="color" /></label>
        ${chSlider('size', 'Length', 2, 20)}${chSlider('gap', 'Gap', 0, 20)}${chSlider('thick', 'Thickness', 1, 6)}
        <label class="row"><span>Centre dot</span><input type="checkbox" data-ch="dot" ${c.dot ? 'checked' : ''} /></label>`;
    } else if (tab === 2) {
      const pct = (v) => Math.round(v * 100) + '%';
      body.innerHTML = slider('volMaster', 'Master volume', 0, 1, 0.01, pct) + slider('volSfx', 'Effects volume', 0, 1, 0.01, pct) +
        slider('volMusic', 'Music volume', 0, 1, 0.01, pct) + toggle('hrtf', '3D headphone audio (HRTF)');
    } else if (tab === 3) {
      body.innerHTML = `<label class="row"><span>Graphics quality</span><select data-key="quality">${['low', 'medium', 'high'].map((v) => `<option ${s.quality === v ? 'selected' : ''}>${v}</option>`).join('')}</select></label>
        <p class="note">Low disables shadows and MSAA and renders at 70% resolution. Medium renders at 90%.</p>`;
    } else {
      body.innerHTML = `<div class="binds">${Object.keys(DEFAULT_BINDS).map((k) => `
        <div class="row bind"><span>${esc(BIND_LABELS[k])}</span><button class="key ${listening === k ? 'listen' : ''}" data-bind="${k}">${listening === k ? 'Press a key…' : esc(keyLabel(s.binds[k]))}</button></div>`).join('')}</div>
        <p class="note">Mouse: left = fire, right = aim, wheel = switch weapon. Esc releases the mouse.</p>`;
    }
  }

  function apply() {
    saveSettings(s);
    app.audio.applyVolumes();
    app.onSettingsChanged?.();
  }

  wrap.addEventListener('input', (e) => {
    const t = e.target;
    if (t.dataset.key) {
      s[t.dataset.key] = t.type === 'checkbox' ? t.checked : t.type === 'range' ? Number(t.value) : t.value;
      const out = t.parentElement.querySelector('output');
      if (out) {
        const v = Number(t.value);
        const k = t.dataset.key;
        out.textContent = k.startsWith('vol') ? Math.round(v * 100) + '%' : k === 'fov' ? v + '°' : v.toFixed(2);
      }
      apply();
    } else if (t.dataset.ch) {
      const k = t.dataset.ch;
      s.crosshair[k] = t.type === 'checkbox' ? t.checked : t.type === 'range' ? Number(t.value) : t.value;
      if (t.type === 'range' || t.type === 'color') {
        const out = t.parentElement.querySelector('output');
        if (out) out.textContent = t.value;
        const pv = body.querySelector('.ch-preview');
        const c = s.crosshair;
        pv.style.cssText = `--cc:${c.color};--cs:${c.size}px;--ct:${c.thick}px;--cg:${c.gap}px`;
      } else render();
      apply();
    } else if (t.dataset.text === 'name') {
      s.name = t.value.slice(0, 16);
      apply();
    }
  });
  wrap.addEventListener('change', (e) => {
    if (e.target.dataset.key === 'quality') { app.renderer.applyQuality(); }
    if (e.target.dataset.text === 'name') app.conn.send({ t: 'name', name: s.name });
  });
  wrap.addEventListener('click', (e) => {
    const t = e.target.closest('button, .modal-wrap');
    if (!t) return;
    if (t === wrap && e.target === wrap) return close();
    if (t.dataset.close !== undefined) return close();
    if (t.dataset.tab !== undefined) { tab = Number(t.dataset.tab); listening = null; render(); app.audio.ui('tick'); }
    if (t.dataset.bind) { listening = t.dataset.bind; render(); }
    if (t.dataset.reset !== undefined) {
      if (tab === 0) Object.assign(s, { sens: 1, adsSens: 0.8, fov: 90, viewBob: true, showFps: false });
      if (tab === 1) s.crosshair = { style: 'cross', color: '#22d3ee', size: 8, gap: 5, thick: 2, dot: true };
      if (tab === 2) Object.assign(s, { volMaster: 0.8, volSfx: 0.9, volMusic: 0.5, hrtf: true });
      if (tab === 3) { s.quality = 'high'; app.renderer.applyQuality(); }
      if (tab === 4) s.binds = { ...DEFAULT_BINDS };
      render();
      apply();
    }
  });
  const onKey = (e) => {
    if (listening) {
      e.preventDefault();
      e.stopPropagation();
      if (e.code !== 'Escape') {
        // swap with any action already using that key
        for (const [k, v] of Object.entries(s.binds)) if (v === e.code && k !== listening) s.binds[k] = s.binds[listening];
        s.binds[listening] = e.code;
      }
      listening = null;
      render();
      apply();
      return;
    }
    if (e.code === 'Escape') close();
  };
  window.addEventListener('keydown', onKey, true);

  function close() {
    window.removeEventListener('keydown', onKey, true);
    wrap.remove();
    apply();
    onClose?.();
  }

  render();
  return close;
}
