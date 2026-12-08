// Shared small WebGL renderer for menu previews: rotating character model on the select
// screen, and procedurally rendered weapon / character thumbnails (cached data URLs).
import * as GL from '../gl/index.js';
import { previewAvatar } from '../engine/CharacterFactory.js';
import { weaponModel } from '../engine/WeaponFactory.js';
import { disposeTree } from '../engine/Renderer.js';

let shared = null;

function getShared() {
  if (shared) return shared;
  const canvas = document.createElement('canvas');
  const renderer = new GL.WebGLRenderer({ canvas, antialias: true, alpha: true, preserveDrawingBuffer: false });
  renderer.outputColorSpace = GL.SRGBColorSpace;
  renderer.toneMapping = GL.ACESFilmicToneMapping;
  renderer.setPixelRatio(Math.min(2, window.devicePixelRatio || 1));
  const lit = () => {
    const sc = new GL.Scene();
    sc.add(new GL.HemisphereLight(0xdfe8ff, 0x302838, 1.7));
    const key = new GL.DirectionalLight(0xffffff, 2.2);
    key.position.set(2, 3, 2.5);
    const rim = new GL.DirectionalLight(0x22d3ee, 1.6);
    rim.position.set(-3, 2, -2);
    sc.add(key, rim);
    return sc;
  };
  // separate scenes: the live character stage vs. one-off thumbnail renders
  shared = { canvas, renderer, scene: lit(), thumbScene: lit() };
  return shared;
}

const thumbCache = new Map();

/** Renders a weapon model to a transparent PNG data URL (cached). */
export function weaponThumb(id, sight = 'iron', muzzle = 'none', w = 220, h = 90) {
  const key = `${id}|${sight}|${muzzle}|${w}x${h}`;
  if (thumbCache.has(key)) return thumbCache.get(key);
  const S = getShared();
  S.renderer.setPixelRatio(1);
  S.renderer.setSize(w, h, false);
  const g = weaponModel(id, { sight, muzzle });
  // fit: rotate so the barrel points right, frame the bounding box
  g.rotation.y = -Math.PI / 2;
  const box = new GL.Box3().setFromObject(g);
  const size = box.getSize(new GL.Vector3());
  const center = box.getCenter(new GL.Vector3());
  g.position.sub(center);
  S.thumbScene.add(g);
  const cam = new GL.OrthographicCamera(-w / 2, w / 2, h / 2, -h / 2, 0.01, 20);
  const scale = Math.min((w * 0.9) / Math.max(size.x, 0.01), (h * 0.85) / Math.max(size.y, 0.01));
  cam.zoom = scale;
  cam.position.set(0, 0.0, 5);
  cam.lookAt(0, 0, 0);
  cam.updateProjectionMatrix();
  S.renderer.setClearColor(0x000000, 0);
  S.renderer.render(S.thumbScene, cam);
  const url = S.canvas.toDataURL('image/png');
  S.thumbScene.remove(g);
  disposeTree(g);
  thumbCache.set(key, url);
  return url;
}

/** Renders a character bust to a data URL (cached). */
export function charThumb(charId, team = 0, w = 160, h = 160) {
  const key = `c|${charId}|${team}|${w}`;
  if (thumbCache.has(key)) return thumbCache.get(key);
  const S = getShared();
  S.renderer.setPixelRatio(1);
  S.renderer.setSize(w, h, false);
  const a = previewAvatar(charId, team);
  a.update({ speed: 0, ground: true, pitch: 0 }, 0.016);
  a.root.rotation.y = 0.45;
  S.thumbScene.add(a.root);
  const cam = new GL.PerspectiveCamera(24, w / h, 0.05, 20);
  cam.position.set(0, 1.55, -2.2);
  cam.lookAt(0, 1.35, 0);
  S.renderer.setClearColor(0x000000, 0);
  S.renderer.render(S.thumbScene, cam);
  const url = S.canvas.toDataURL('image/png');
  S.thumbScene.remove(a.root);
  a.dispose();
  thumbCache.set(key, url);
  return url;
}

/** Live rotating character preview mounted into a container element. */
export class CharacterStage {
  constructor(container) {
    this.container = container;
    this.S = getShared();
    this.avatar = null;
    this.angle = 0.3;
    this.dragging = false;
    this.lastX = 0;
    this.velocity = 0.4;
    this.t = 0;
    const S = this.S;
    container.append(S.canvas);
    S.canvas.className = 'stage-canvas';
    this.onDown = (e) => { this.dragging = true; this.lastX = e.clientX; };
    this.onMove = (e) => { if (!this.dragging) return; const dx = e.clientX - this.lastX; this.lastX = e.clientX; this.angle += dx * 0.01; this.velocity = dx * 0.3; };
    this.onUp = () => { this.dragging = false; };
    S.canvas.addEventListener('pointerdown', this.onDown);
    window.addEventListener('pointermove', this.onMove);
    window.addEventListener('pointerup', this.onUp);
    this.floor = new GL.Mesh(new GL.CircleGeometry(0.9, 48), new GL.MeshBasicMaterial({ color: 0x22d3ee, transparent: true, opacity: 0.12 }));
    this.floor.rotation.x = -Math.PI / 2;
    this.ring = new GL.Mesh(new GL.RingGeometry(0.88, 0.92, 64), new GL.MeshBasicMaterial({ color: 0x22d3ee, transparent: true, opacity: 0.6, side: GL.DoubleSide }));
    this.ring.rotation.x = -Math.PI / 2;
    this.ring.position.y = 0.005;
    S.scene.add(this.floor, this.ring);
    this.camera = new GL.PerspectiveCamera(30, 1, 0.05, 50);
    this.camera.position.set(0, 1.25, -4.4);
    this.camera.lookAt(0, 0.95, 0);
  }

  set(charId, team, weaponId) {
    const key = `${charId}|${team}|${weaponId}`;
    if (key === this.key) return;
    this.key = key;
    if (this.avatar) { this.S.scene.remove(this.avatar.root); this.avatar.dispose(); }
    this.avatar = charId ? previewAvatar(charId, team, weaponId) : null;
    if (this.avatar) this.S.scene.add(this.avatar.root);
    const col = team === 1 ? 0xfb923c : 0x22d3ee;
    this.floor.material.color.setHex(col);
    this.ring.material.color.setHex(col);
  }

  render(dt) {
    const S = this.S;
    const w = this.container.clientWidth, h = this.container.clientHeight;
    if (!w || !h) return;
    if (S.canvas.parentNode !== this.container) this.container.append(S.canvas);
    S.renderer.setPixelRatio(Math.min(2, window.devicePixelRatio || 1));
    S.renderer.setSize(w, h, false);
    this.camera.aspect = w / h;
    this.camera.updateProjectionMatrix();
    this.t += dt;
    if (!this.dragging) { this.velocity += (0.35 - this.velocity) * Math.min(1, dt * 2); this.angle += this.velocity * dt; }
    if (this.avatar) {
      this.avatar.root.rotation.y = this.angle;
      this.avatar.update({ speed: 0, ground: true, pitch: Math.sin(this.t * 0.8) * 0.08 }, dt);
    }
    this.ring.scale.setScalar(1 + Math.sin(this.t * 2) * 0.03);
    S.renderer.setClearColor(0x000000, 0);
    S.renderer.render(S.scene, this.camera);
  }

  dispose() {
    const S = this.S;
    S.canvas.removeEventListener('pointerdown', this.onDown);
    window.removeEventListener('pointermove', this.onMove);
    window.removeEventListener('pointerup', this.onUp);
    if (this.avatar) { S.scene.remove(this.avatar.root); this.avatar.dispose(); this.avatar = null; }
    S.scene.remove(this.floor, this.ring);
    this.floor.geometry.dispose(); this.ring.geometry.dispose();
    S.canvas.remove();
  }
}
