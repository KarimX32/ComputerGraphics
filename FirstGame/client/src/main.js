// BoomGL client bootstrap: connection, screen routing, menu background, game loop.
import { Connection } from './net/Connection.js';
import { Renderer } from './engine/Renderer.js';
import { MapView } from './engine/MapBuilder.js';
import { warmup } from './engine/textures.js';
import { AudioEngine } from './audio/AudioEngine.js';
import { Input } from './game/Input.js';
import { Game } from './game/Game.js';
import { loadSettings, saveSettings } from './game/settings.js';
import { Hud } from './ui/Hud.js';
import { openSettings } from './ui/Settings.js';
import { MenuScreen, LobbyScreen, CarouselScreen, SelectScreen, LoadingScreen, ResultsScreen } from './ui/screens.js';
import { toast } from './ui/dom.js';
import { PHASE } from '../../shared/protocol.js';
import { loadMap } from '../../shared/maps/index.js';

const SESSION_KEY = 'overdrive.session';

class App {
  constructor() {
    this.settings = loadSettings();
    this.canvas = document.getElementById('game');
    this.uiRoot = document.getElementById('ui');
    try {
      this.renderer = new Renderer(this.canvas, this.settings);
    } catch (e) {
      this.fatal('Your browser does not support WebGL2 (OpenGL ES 3.0). Try an up-to-date Chrome, Edge or Firefox.');
      throw e;
    }
    this.audio = new AudioEngine(this.settings);
    this.input = new Input(this.canvas, this.settings);
    this.hud = new Hud(document.getElementById('hud'), this.settings);
    this.conn = new Connection();
    this.room = null;
    this.game = null;
    this.screen = null;
    this.screenName = '';
    this.chatHistory = [];
    this.lastResults = null;
    this.bg = null;
    this.last = performance.now();
    this.onSettingsChanged = () => {
      this.hud.buildCrosshair();
      if (this.game) this.game.applyFov();
      this.renderer.camera.fov = this.game ? this.renderer.camera.fov : 60;
    };

    // audio needs a user gesture
    const unlock = async () => {
      window.removeEventListener('pointerdown', unlock);
      window.removeEventListener('keydown', unlock);
      await this.audio.init();
      if (!this.game) this.audio.startMusic();
    };
    window.addEventListener('pointerdown', unlock);
    window.addEventListener('keydown', unlock);

    // click the canvas during a match to capture the mouse
    this.canvas.addEventListener('click', () => { if (this.game && !this.game.chatOpen) this.input.lock(); });
    document.getElementById('hud').addEventListener('click', (e) => {
      if (this.game && !e.target.closest('button, input, select, #h-pause') && !this.game.chatOpen) this.input.lock();
    });

    this.wireNetwork();
    this.buildMenuBackground();
    this.show('menu');
    this.connect();
    requestAnimationFrame((t) => this.loop(t));
  }

  fatal(text) {
    document.getElementById('ui').innerHTML = `<div class="screen fatal"><h1>BoomGL</h1><p>${text}</p></div>`;
  }

  // ------------------------------------------------------------------ network
  async connect() {
    try {
      await this.conn.connect();
      this.reconnecting = false;
      this.conn.send({ t: 'name', name: this.settings.name });
      this.screen?.update?.();
      // resume a session after a refresh / drop
      const sess = JSON.parse(sessionStorage.getItem(SESSION_KEY) || 'null');
      const hash = location.hash.replace('#', '').toUpperCase();
      if (sess && sess.code && (!hash || hash === sess.code)) {
        this.conn.send({ t: 'join', code: sess.code, name: this.settings.name, token: sess.token });
      }
    } catch {
      this.scheduleReconnect();
    }
  }

  scheduleReconnect() {
    if (this.reconnecting) return;
    this.reconnecting = true;
    toast('Connection lost — reconnecting…', 'err');
    setTimeout(() => { this.reconnecting = false; this.connect(); }, 2000);
  }

  wireNetwork() {
    const c = this.conn;
    c.on('close', () => { this.screen?.update?.(); this.scheduleReconnect(); });
    c.on('joined', (m) => {
      this.conn.id = m.id;
      sessionStorage.setItem(SESSION_KEY, JSON.stringify({ code: m.code, token: m.token }));
      history.replaceState(null, '', '#' + m.code);
      if (m.reconnect) toast('Reconnected to room ' + m.code);
    });
    c.on('room', (m) => this.onRoom(m));
    c.on('match', (m) => this.startGame(m));
    c.on('results', (m) => { this.lastResults = m.results; });
    c.on('chat', (m) => {
      this.chatHistory.push(m);
      if (this.chatHistory.length > 40) this.chatHistory.shift();
      if (this.screenName === 'lobby') this.screen.chat(m);
    });
    c.on('err', (m) => { toast(m.msg, 'err'); this.audio.ui('deny'); });
    c.on('kicked', () => { toast('You were kicked from the room', 'err'); this.toMenu(); });
    c.on('left', () => this.toMenu());
  }

  createRoom(name) {
    if (!this.conn.open) return toast('Not connected to the server yet', 'err');
    this.conn.send({ t: 'create', name });
  }

  joinRoom(code, name) {
    if (!this.conn.open) return toast('Not connected to the server yet', 'err');
    const sess = JSON.parse(sessionStorage.getItem(SESSION_KEY) || 'null');
    this.conn.send({ t: 'join', code, name, token: sess && sess.code === code ? sess.token : undefined });
  }

  leaveRoom() {
    this.conn.send({ t: 'leave' });
    this.toMenu();
  }

  toMenu() {
    sessionStorage.removeItem(SESSION_KEY);
    history.replaceState(null, '', location.pathname);
    this.room = null;
    this.chatHistory = [];
    this.stopGame();
    this.show('menu');
  }

  onRoom(m) {
    const prev = this.room;
    this.room = m;
    const phase = m.phase;
    if (phase === PHASE.LOBBY) { if (this.game) this.stopGame(); this.show('lobby'); }
    else if (phase === PHASE.ROLL) { if (this.game) this.stopGame(); this.show('roll'); }
    else if (phase === PHASE.SELECT) this.show('select');
    else if (phase === PHASE.LOADING) this.show(this.game ? 'loading' : 'loading');
    else if (phase === PHASE.MATCH) this.show(this.game ? 'none' : 'loading');
    else if (phase === PHASE.RESULTS) { if (this.game) this.stopGame(); this.show('results'); }
    if (prev && prev.phase === m.phase) this.screen?.update?.();
  }

  // ------------------------------------------------------------------ screens
  show(name) {
    if (name === this.screenName && this.screen) { this.screen.update?.(); return; }
    this.screen?.unmount();
    this.screen = null;
    this.screenName = name;
    const S = { menu: MenuScreen, lobby: LobbyScreen, roll: CarouselScreen, select: SelectScreen, loading: LoadingScreen, results: ResultsScreen }[name];
    if (S) {
      this.screen = new S(this);
      this.screen.mount(this.uiRoot);
    }
    this.uiRoot.classList.toggle('hidden', !S);
    if (name === 'menu' || name === 'lobby') this.audio.startMusic?.();
    if (!this.game && !this.bg) this.buildMenuBackground();
  }

  openSettings(onClose) {
    if (this.game) this.input.unlock();
    openSettings(this, () => { this.onSettingsChanged(); onClose?.(); });
  }

  // ------------------------------------------------------------------ game
  startGame(init) {
    this.stopGame();
    this.disposeBackground();
    this.audio.stopMusic?.();
    try {
      this.game = new Game({
        renderer: this.renderer, audio: this.audio, conn: this.conn, settings: this.settings, input: this.input, hud: this.hud,
        onLeave: () => this.leaveRoom(),
        openSettings: (cb) => this.openSettings(cb),
      }, init);
    } catch (e) {
      console.error(e);
      toast('Failed to start the match: ' + e.message, 'err');
      return;
    }
    if (this.room?.phase === PHASE.MATCH) this.show('none');
    // grab the mouse right away if this was triggered by a click (browsers may refuse otherwise)
    setTimeout(() => this.input.lock(), 50);
  }

  stopGame() {
    if (!this.game) return;
    this.game.dispose();
    this.game = null;
    this.input.enabled = false;
    this.input.unlock();
    this.buildMenuBackground();
  }

  // ------------------------------------------------------------------ menu background
  buildMenuBackground() {
    if (this.bg || this.game) return;
    try {
      const id = ['dusthaven', 'harborline', 'frostpeak'][Math.floor(Math.random() * 3)];
      this.renderer.clearScene();
      const { data } = loadMap(id);
      const view = new MapView(this.renderer, data, this.settings);
      this.bg = { view, t: Math.random() * 100 };
      const cam = this.renderer.camera;
      cam.fov = 55;
      cam.updateProjectionMatrix();
    } catch (e) {
      console.warn('menu background failed', e);
    }
  }

  disposeBackground() {
    if (!this.bg) return;
    this.bg.view.dispose();
    this.renderer.clearScene();
    this.bg = null;
  }

  // ------------------------------------------------------------------ loop
  loop(now) {
    requestAnimationFrame((t) => this.loop(t));
    const dt = Math.min(0.1, (now - this.last) / 1000);
    this.last = now;
    try {
      this.step(now, dt);
    } catch (e) {
      // never let one bad frame kill the render loop
      if (!this.loggedFrameError) { this.loggedFrameError = true; console.error('frame error', e); }
    }
  }

  step(now, dt) {
    if (this.game) {
      this.game.frame(dt);
      this.renderer.adapt(dt);
    } else if (this.bg) {
      const b = this.bg;
      b.t += dt * 0.05;
      const cam = this.renderer.camera;
      cam.position.set(Math.sin(b.t) * 34, 17 + Math.sin(b.t * 0.7) * 3, Math.cos(b.t) * 34);
      cam.lookAt(0, 2, 0);
      b.view.update(now / 1000, dt);
      this.renderer.post.uniforms.uBlack.value = 0;
      this.renderer.render(now / 1000, false);
    }
    this.screen?.frame?.(dt);
  }
}

window.addEventListener('DOMContentLoaded', () => {
  try {
    warmup?.();
  } catch { /* texture warmup is optional */ }
  window.app = new App();
});

export { saveSettings };
