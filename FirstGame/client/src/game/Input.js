// Keyboard + mouse input with pointer lock and rebindable keys.
import { BTN } from '../../../shared/constants.js';

export class Input {
  constructor(canvas, settings) {
    this.canvas = canvas;
    this.settings = settings;
    this.keys = new Set();
    this.mouse = { left: false, right: false };
    this.dx = 0;
    this.dy = 0;
    this.wheel = 0;
    this.locked = false;
    this.enabled = false;
    this.pressedOnce = new Set();
    this.listeners = [];

    const on = (t, e, f, o) => { t.addEventListener(e, f, o); this.listeners.push([t, e, f, o]); };
    on(document, 'keydown', (e) => {
      if (!this.enabled) return;
      if (e.target && (e.target.tagName === 'INPUT' || e.target.tagName === 'TEXTAREA')) return;
      if (e.code === 'Tab' || e.code === 'Space') e.preventDefault();
      if (!this.keys.has(e.code)) this.pressedOnce.add(e.code);
      this.keys.add(e.code);
    });
    on(document, 'keyup', (e) => { this.keys.delete(e.code); });
    on(window, 'blur', () => { this.keys.clear(); this.mouse.left = this.mouse.right = false; });
    on(document, 'mousedown', (e) => {
      if (!this.enabled || !this.locked) return;
      if (e.button === 0) { this.mouse.left = true; this.leftLatch = true; }
      if (e.button === 2) this.mouse.right = true;
    });
    on(document, 'mouseup', (e) => {
      if (e.button === 0) this.mouse.left = false;
      if (e.button === 2) this.mouse.right = false;
    });
    on(document, 'contextmenu', (e) => { if (this.enabled) e.preventDefault(); });
    on(document, 'mousemove', (e) => {
      if (!this.locked) return;
      // ignore absurd spikes some browsers emit when locking
      if (Math.abs(e.movementX) > 600 || Math.abs(e.movementY) > 600) return;
      this.dx += e.movementX;
      this.dy += e.movementY;
    });
    on(document, 'wheel', (e) => { if (this.locked) this.wheel += Math.sign(e.deltaY); }, { passive: true });
    on(document, 'pointerlockchange', () => {
      this.locked = document.pointerLockElement === this.canvas;
      if (!this.locked) { this.mouse.left = this.mouse.right = false; this.keys.clear(); }
      this.onLockChange?.(this.locked);
    });
  }

  lock() {
    if (this.locked || document.pointerLockElement) return;
    const now = performance.now();
    if (this.lastLockTry && now - this.lastLockTry < 1200) return; // browsers rate-limit lock requests
    this.lastLockTry = now;
    try {
      const p = this.canvas.requestPointerLock?.({ unadjustedMovement: true });
      if (p && p.catch) {
        p.catch(() => {
          // unadjustedMovement unsupported -> plain lock
          try { const q = this.canvas.requestPointerLock(); q?.catch?.(() => {}); } catch { /* ignore */ }
        });
      }
    } catch { /* ignore */ }
  }

  /** Called once per simulation tick after reading buttons. */
  consumeLatch() { this.leftLatch = false; }

  unlock() { if (document.pointerLockElement) document.exitPointerLock(); }

  down(action) { return this.keys.has(this.settings.binds[action]); }

  /** True once per key press. */
  pressed(action) {
    const code = this.settings.binds[action];
    if (this.pressedOnce.has(code)) { this.pressedOnce.delete(code); return true; }
    return false;
  }

  consumeMouse() {
    const d = [this.dx, this.dy];
    this.dx = this.dy = 0;
    return d;
  }

  consumeWheel() { const w = this.wheel; this.wheel = 0; return w; }

  endFrame() { this.pressedOnce.clear(); }

  buttons(propMode = false) {
    let b = 0;
    if (!this.locked) return 0;
    if (this.down('forward')) b |= BTN.FWD;
    if (this.down('back')) b |= BTN.BACK;
    if (this.down('left')) b |= BTN.LEFT;
    if (this.down('right')) b |= BTN.RIGHT;
    if (this.down('jump')) b |= BTN.JUMP;
    if (this.down('crouch') || this.keys.has('ControlLeft')) b |= BTN.CROUCH;
    if (this.down('sprint')) b |= BTN.SPRINT;
    // a click shorter than one tick still counts as a shot
    if (this.mouse.left || this.leftLatch) b |= BTN.FIRE;
    if (this.mouse.right) b |= BTN.ADS;
    if (this.down('reload')) b |= propMode ? BTN.LOCKROT : BTN.RELOAD;
    if (this.down('ability')) b |= BTN.ABILITY;
    if (this.down('gadget')) b |= BTN.GADGET;
    if (this.down('interact')) b |= BTN.INTERACT;
    if (this.down('transform')) b |= BTN.TRANSFORM;
    if (this.down('whistle')) b |= BTN.WHISTLE;
    return b;
  }

  dispose() {
    for (const [t, e, f, o] of this.listeners) t.removeEventListener(e, f, o);
  }
}
