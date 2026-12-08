// BoomGL engine — scene graph (Object3D tree), vertex buffers, cameras, lights, fog,
// textures and offscreen render targets. Pure data: nothing here talks to WebGL; the
// renderer uploads whatever it finds and listens for 'dispose' to free GPU memory.
import { Vector2, Vector3, Quaternion, Euler, Matrix4, Matrix3, Color, Box3, Sphere } from './math.js';
import { RepeatWrapping, ClampToEdgeWrapping, LinearFilter, LinearMipmapLinearFilter, UnsignedByteType, LinearSRGBColorSpace } from './constants.js';

let nextId = 1;

export class EventDispatcher {
  addEventListener(type, fn) {
    if (!this._listeners) this._listeners = {};
    (this._listeners[type] ||= []).includes(fn) || this._listeners[type].push(fn);
  }
  removeEventListener(type, fn) {
    const l = this._listeners?.[type];
    if (l) { const i = l.indexOf(fn); if (i >= 0) l.splice(i, 1); }
  }
  dispatchEvent(ev) {
    const l = this._listeners?.[ev.type];
    if (!l) return;
    ev.target = this;
    for (const fn of l.slice()) fn.call(this, ev);
  }
}

// ------------------------------------------------------------------ vertex data
export class BufferAttribute {
  constructor(array, itemSize, normalized = false) {
    this.array = array;
    this.itemSize = itemSize;
    this.count = array.length / itemSize;
    this.normalized = normalized;
    this.version = 0;
    this.dynamic = false;
  }
  get isBufferAttribute() { return true; }
  set needsUpdate(v) { if (v) this.version++; }
  setUsage() { this.dynamic = true; return this; }
  getX(i) { return this.array[i * this.itemSize]; }
  getY(i) { return this.array[i * this.itemSize + 1]; }
  getZ(i) { return this.array[i * this.itemSize + 2]; }
  getW(i) { return this.array[i * this.itemSize + 3]; }
  setX(i, v) { this.array[i * this.itemSize] = v; return this; }
  setY(i, v) { this.array[i * this.itemSize + 1] = v; return this; }
  setZ(i, v) { this.array[i * this.itemSize + 2] = v; return this; }
  setW(i, v) { this.array[i * this.itemSize + 3] = v; return this; }
  setXY(i, x, y) { i *= this.itemSize; this.array[i] = x; this.array[i + 1] = y; return this; }
  setXYZ(i, x, y, z) { i *= this.itemSize; this.array[i] = x; this.array[i + 1] = y; this.array[i + 2] = z; return this; }
  setXYZW(i, x, y, z, w) { i *= this.itemSize; this.array[i] = x; this.array[i + 1] = y; this.array[i + 2] = z; this.array[i + 3] = w; return this; }
  copyArray(a) { this.array.set(a); return this; }
  clone() { return new BufferAttribute(this.array.slice(), this.itemSize, this.normalized); }
  applyMatrix4(m) {
    for (let i = 0; i < this.count; i++) {
      _v.set(this.getX(i), this.getY(i), this.getZ(i)).applyMatrix4(m);
      this.setXYZ(i, _v.x, _v.y, _v.z);
    }
    return this;
  }
  applyNormalMatrix(m3) {
    for (let i = 0; i < this.count; i++) {
      _v.set(this.getX(i), this.getY(i), this.getZ(i)).applyMatrix3(m3).normalize();
      this.setXYZ(i, _v.x, _v.y, _v.z);
    }
    return this;
  }
}

export class Float32BufferAttribute extends BufferAttribute {
  constructor(array, itemSize, normalized) { super(new Float32Array(array), itemSize, normalized); }
}

const _v = new Vector3(), _v2 = new Vector3(), _v3 = new Vector3(), _m = new Matrix4(), _n3 = new Matrix3();

export class BufferGeometry extends EventDispatcher {
  constructor() {
    super();
    this.id = nextId++;
    this.attributes = {};
    this.index = null;
    this.boundingBox = null;
    this.boundingSphere = null;
    this.drawRange = { start: 0, count: Infinity };
    this.userData = {};
  }
  get isBufferGeometry() { return true; }
  setAttribute(name, attr) { this.attributes[name] = attr; return this; }
  getAttribute(name) { return this.attributes[name]; }
  hasAttribute(name) { return this.attributes[name] !== undefined; }
  deleteAttribute(name) { delete this.attributes[name]; return this; }
  getIndex() { return this.index; }
  setIndex(index) {
    if (Array.isArray(index)) {
      let max = 0;
      for (const i of index) if (i > max) max = i;
      index = new BufferAttribute(max > 65535 ? new Uint32Array(index) : new Uint16Array(index), 1);
    }
    this.index = index;
    return this;
  }
  setDrawRange(start, count) { this.drawRange.start = start; this.drawRange.count = count; }
  setFromPoints(points) {
    const a = [];
    for (const p of points) a.push(p.x, p.y, p.z || 0);
    return this.setAttribute('position', new Float32BufferAttribute(a, 3));
  }
  applyMatrix4(m) {
    const p = this.attributes.position;
    if (p) { p.applyMatrix4(m); p.needsUpdate = true; }
    const n = this.attributes.normal;
    if (n) { n.applyNormalMatrix(_n3.getNormalMatrix(m)); n.needsUpdate = true; }
    if (this.boundingBox) this.computeBoundingBox();
    if (this.boundingSphere) this.computeBoundingSphere();
    return this;
  }
  translate(x, y, z) { return this.applyMatrix4(_m.makeTranslation(x, y, z)); }
  scale(x, y, z) { return this.applyMatrix4(_m.makeScale(x, y, z)); }
  rotateX(a) { return this.applyMatrix4(_m.makeRotationX(a)); }
  rotateY(a) { return this.applyMatrix4(_m.makeRotationY(a)); }
  rotateZ(a) { return this.applyMatrix4(_m.makeRotationZ(a)); }
  computeBoundingBox() {
    if (!this.boundingBox) this.boundingBox = new Box3();
    const p = this.attributes.position;
    if (p) this.boundingBox.setFromBufferAttribute(p); else this.boundingBox.makeEmpty();
    return this;
  }
  computeBoundingSphere() {
    if (!this.boundingSphere) this.boundingSphere = new Sphere();
    const p = this.attributes.position;
    if (!p || p.count === 0) { this.boundingSphere.center.set(0, 0, 0); this.boundingSphere.radius = 0; return this; }
    const box = _box.setFromBufferAttribute(p);
    const c = box.getCenter(this.boundingSphere.center);
    let r2 = 0;
    for (let i = 0; i < p.count; i++) r2 = Math.max(r2, c.distanceToSquared(_v.set(p.getX(i), p.getY(i), p.getZ(i))));
    this.boundingSphere.radius = Math.sqrt(r2);
    return this;
  }
  /** Smooth normals for indexed geometry, face normals for triangle soup. */
  computeVertexNormals() {
    const p = this.attributes.position;
    if (!p) return this;
    let n = this.attributes.normal;
    if (!n || n.count !== p.count) { n = new BufferAttribute(new Float32Array(p.count * 3), 3); this.setAttribute('normal', n); }
    else n.array.fill(0);
    const pa = _v, pb = _v2, pc = _v3, cb = new Vector3(), ab = new Vector3();
    const face = (a, b, c) => {
      pa.set(p.getX(a), p.getY(a), p.getZ(a)); pb.set(p.getX(b), p.getY(b), p.getZ(b)); pc.set(p.getX(c), p.getY(c), p.getZ(c));
      cb.subVectors(pc, pb); ab.subVectors(pa, pb); cb.cross(ab);
      return cb;
    };
    if (this.index) {
      const idx = this.index.array;
      for (let i = 0; i < idx.length; i += 3) {
        const a = idx[i], b = idx[i + 1], c = idx[i + 2];
        const f = face(a, b, c);
        for (const k of [a, b, c]) n.setXYZ(k, n.getX(k) + f.x, n.getY(k) + f.y, n.getZ(k) + f.z);
      }
    } else {
      for (let i = 0; i < p.count; i += 3) {
        const f = face(i, i + 1, i + 2);
        for (let k = i; k < i + 3; k++) n.setXYZ(k, f.x, f.y, f.z);
      }
    }
    for (let i = 0; i < n.count; i++) {
      _v.set(n.getX(i), n.getY(i), n.getZ(i)).normalize();
      n.setXYZ(i, _v.x, _v.y, _v.z);
    }
    n.needsUpdate = true;
    return this;
  }
  /** Expand indexed geometry into one vertex per triangle corner. */
  toNonIndexed() {
    if (!this.index) return this.clone();
    const idx = this.index.array;
    const g = new BufferGeometry();
    for (const [name, a] of Object.entries(this.attributes)) {
      const s = a.itemSize, src = a.array;
      const out = new a.array.constructor(idx.length * s);
      for (let i = 0; i < idx.length; i++) for (let k = 0; k < s; k++) out[i * s + k] = src[idx[i] * s + k];
      g.setAttribute(name, new BufferAttribute(out, s, a.normalized));
    }
    return g;
  }
  clone() {
    const g = new BufferGeometry();
    for (const [name, a] of Object.entries(this.attributes)) g.setAttribute(name, a.clone());
    if (this.index) g.setIndex(this.index.clone());
    g.drawRange = { ...this.drawRange };
    if (this.boundingBox) g.boundingBox = this.boundingBox.clone();
    if (this.boundingSphere) g.boundingSphere = new Sphere().copy(this.boundingSphere);
    return g;
  }
  dispose() { this.dispatchEvent({ type: 'dispose' }); }
}
const _box = new Box3();

// ------------------------------------------------------------------ scene graph
const _q = new Quaternion(), _target = new Vector3(), _pos = new Vector3();

export class Object3D extends EventDispatcher {
  constructor() {
    super();
    this.id = nextId++;
    this.name = '';
    this.parent = null;
    this.children = [];
    this.up = new Vector3(0, 1, 0);
    this.position = new Vector3();
    this.rotation = new Euler();
    this.quaternion = new Quaternion();
    this.scale = new Vector3(1, 1, 1);
    // keep the two rotation representations in sync whichever one gets written
    this.rotation._onChange(() => this.quaternion.setFromEuler(this.rotation, false));
    this.quaternion._onChange(() => this.rotation.setFromQuaternion(this.quaternion, undefined, false));
    this.matrix = new Matrix4();
    this.matrixWorld = new Matrix4();
    this.matrixAutoUpdate = true;
    this.visible = true;
    this.castShadow = false;
    this.receiveShadow = false;
    this.frustumCulled = true;
    this.renderOrder = 0;
    this.userData = {};
  }
  get isObject3D() { return true; }

  add(...objs) {
    for (const o of objs) {
      if (!o || o === this) continue;
      if (o.parent) o.parent.remove(o);
      o.parent = this;
      this.children.push(o);
    }
    return this;
  }
  remove(...objs) {
    for (const o of objs) {
      const i = this.children.indexOf(o);
      if (i >= 0) { o.parent = null; this.children.splice(i, 1); }
    }
    return this;
  }
  removeFromParent() { this.parent?.remove(this); return this; }
  clear() { for (const c of this.children) c.parent = null; this.children.length = 0; return this; }
  /** Re-parent while keeping the world transform. */
  attach(o) {
    this.updateWorldMatrix(true, false);
    _m.copy(this.matrixWorld).invert();
    if (o.parent) { o.parent.updateWorldMatrix(true, false); _m.multiply(o.parent.matrixWorld); }
    o.applyMatrix4(_m);
    this.add(o);
    o.updateWorldMatrix(false, true);
    return this;
  }
  applyMatrix4(m) {
    if (this.matrixAutoUpdate) this.updateMatrix();
    this.matrix.premultiply(m);
    this.matrix.decompose(this.position, this.quaternion, this.scale);
  }
  traverse(fn) { fn(this); for (const c of this.children) c.traverse(fn); }
  traverseVisible(fn) { if (!this.visible) return; fn(this); for (const c of this.children) c.traverseVisible(fn); }
  getObjectByName(name) {
    if (this.name === name) return this;
    for (const c of this.children) { const r = c.getObjectByName(name); if (r) return r; }
    return undefined;
  }

  rotateOnAxis(axis, a) { this.quaternion.multiply(_q.setFromAxisAngle(axis, a)); return this; }
  rotateX(a) { return this.rotateOnAxis(AX, a); }
  rotateY(a) { return this.rotateOnAxis(AY, a); }
  rotateZ(a) { return this.rotateOnAxis(AZ, a); }
  translateOnAxis(axis, d) { this.position.addScaledVector(_v.copy(axis).applyQuaternion(this.quaternion), d); return this; }
  translateX(d) { return this.translateOnAxis(AX, d); }
  translateY(d) { return this.translateOnAxis(AY, d); }
  translateZ(d) { return this.translateOnAxis(AZ, d); }

  /** Cameras and lights aim their -Z axis at the target, everything else its +Z axis. */
  lookAt(x, y, z) {
    if (x.isVector3) _target.copy(x); else _target.set(x, y, z);
    this.updateWorldMatrix(true, false);
    _pos.setFromMatrixPosition(this.matrixWorld);
    if (this.isCamera || this.isLight) _m.lookAt(_pos, _target, this.up);
    else _m.lookAt(_target, _pos, this.up);
    this.quaternion.setFromRotationMatrix(_m);
    if (this.parent) {
      _m.extractRotationFrom(this.parent.matrixWorld);
      _q.setFromRotationMatrix(_m);
      this.quaternion.premultiply(_q.invert());
    }
  }

  updateMatrix() { this.matrix.compose(this.position, this.quaternion, this.scale); }
  updateMatrixWorld() {
    if (this.matrixAutoUpdate) this.updateMatrix();
    if (this.parent) this.matrixWorld.multiplyMatrices(this.parent.matrixWorld, this.matrix);
    else this.matrixWorld.copy(this.matrix);
    const c = this.children;
    for (let i = 0; i < c.length; i++) c[i].updateMatrixWorld();
  }
  updateWorldMatrix(parents, children) {
    if (parents && this.parent) this.parent.updateWorldMatrix(true, false);
    if (this.matrixAutoUpdate) this.updateMatrix();
    if (this.parent) this.matrixWorld.multiplyMatrices(this.parent.matrixWorld, this.matrix);
    else this.matrixWorld.copy(this.matrix);
    if (children) for (const c of this.children) c.updateWorldMatrix(false, true);
  }
  getWorldPosition(t = new Vector3()) { this.updateWorldMatrix(true, false); return t.setFromMatrixPosition(this.matrixWorld); }
  getWorldQuaternion(t = new Quaternion()) { this.updateWorldMatrix(true, false); this.matrixWorld.decompose(_pos, t, _v); return t; }
  getWorldScale(t = new Vector3()) { this.updateWorldMatrix(true, false); this.matrixWorld.decompose(_pos, _q, t); return t; }
  getWorldDirection(t = new Vector3()) {
    this.updateWorldMatrix(true, false);
    const e = this.matrixWorld.elements;
    return t.set(e[8], e[9], e[10]).normalize();
  }
  localToWorld(v) { this.updateWorldMatrix(true, false); return v.applyMatrix4(this.matrixWorld); }
  worldToLocal(v) { this.updateWorldMatrix(true, false); return v.applyMatrix4(_m.copy(this.matrixWorld).invert()); }

  copy(src, recursive = true) {
    this.name = src.name;
    this.up.copy(src.up);
    this.position.copy(src.position);
    this.rotation.order = src.rotation.order;
    this.quaternion.copy(src.quaternion);
    this.scale.copy(src.scale);
    this.matrix.copy(src.matrix);
    this.matrixWorld.copy(src.matrixWorld);
    this.matrixAutoUpdate = src.matrixAutoUpdate;
    this.visible = src.visible;
    this.castShadow = src.castShadow;
    this.receiveShadow = src.receiveShadow;
    this.frustumCulled = src.frustumCulled;
    this.renderOrder = src.renderOrder;
    this.userData = JSON.parse(JSON.stringify(src.userData || {}));
    if (recursive) for (const c of src.children) this.add(c.clone());
    return this;
  }
  clone(recursive) { return new this.constructor().copy(this, recursive); }
}
const AX = new Vector3(1, 0, 0), AY = new Vector3(0, 1, 0), AZ = new Vector3(0, 0, 1);

/** Upper 3x3 rotation of a (possibly scaled) matrix. */
Matrix4.prototype.extractRotationFrom = function (m) {
  const te = this.elements, me = m.elements;
  const sx = 1 / Math.hypot(me[0], me[1], me[2]), sy = 1 / Math.hypot(me[4], me[5], me[6]), sz = 1 / Math.hypot(me[8], me[9], me[10]);
  te[0] = me[0] * sx; te[1] = me[1] * sx; te[2] = me[2] * sx; te[3] = 0;
  te[4] = me[4] * sy; te[5] = me[5] * sy; te[6] = me[6] * sy; te[7] = 0;
  te[8] = me[8] * sz; te[9] = me[9] * sz; te[10] = me[10] * sz; te[11] = 0;
  te[12] = 0; te[13] = 0; te[14] = 0; te[15] = 1;
  return this;
};

export class Group extends Object3D { get isGroup() { return true; } }

export class Scene extends Object3D {
  constructor() { super(); this.background = null; this.fog = null; }
  get isScene() { return true; }
}

export class Fog {
  constructor(color, near = 1, far = 1000) { this.color = new Color(color); this.near = near; this.far = far; }
  get isFog() { return true; }
}

export class Mesh extends Object3D {
  constructor(geometry = new BufferGeometry(), material = null) { super(); this.geometry = geometry; this.material = material; }
  get isMesh() { return true; }
  copy(src, rec) { super.copy(src, rec); this.geometry = src.geometry; this.material = src.material; return this; }
}

export class Points extends Object3D {
  constructor(geometry = new BufferGeometry(), material = null) { super(); this.geometry = geometry; this.material = material; }
  get isPoints() { return true; }
}

export class Line extends Object3D {
  constructor(geometry = new BufferGeometry(), material = null) { super(); this.geometry = geometry; this.material = material; }
  get isLine() { return true; }
  /** Cumulative length along the strip, used by dashed lines. */
  computeLineDistances() {
    const p = this.geometry.attributes.position;
    let d = this.geometry.attributes.lineDistance;
    if (!d || d.count !== p.count) { d = new BufferAttribute(new Float32Array(p.count), 1); this.geometry.setAttribute('lineDistance', d); }
    let acc = 0;
    d.array[0] = 0;
    for (let i = 1; i < p.count; i++) {
      acc += Math.hypot(p.getX(i) - p.getX(i - 1), p.getY(i) - p.getY(i - 1), p.getZ(i) - p.getZ(i - 1));
      d.array[i] = acc;
    }
    d.needsUpdate = true;
    return this;
  }
}

// ------------------------------------------------------------------ cameras
export class Camera extends Object3D {
  constructor() {
    super();
    this.matrixWorldInverse = new Matrix4();
    this.projectionMatrix = new Matrix4();
    this.projectionMatrixInverse = new Matrix4();
  }
  get isCamera() { return true; }
  updateMatrixWorld() { super.updateMatrixWorld(); this.matrixWorldInverse.copy(this.matrixWorld).invert(); }
  updateWorldMatrix(p, c) { super.updateWorldMatrix(p, c); this.matrixWorldInverse.copy(this.matrixWorld).invert(); }
  getWorldDirection(t = new Vector3()) {
    this.updateWorldMatrix(true, false);
    const e = this.matrixWorld.elements;
    return t.set(-e[8], -e[9], -e[10]).normalize();
  }
}

export class PerspectiveCamera extends Camera {
  constructor(fov = 50, aspect = 1, near = 0.1, far = 2000) {
    super();
    this.fov = fov; this.aspect = aspect; this.near = near; this.far = far; this.zoom = 1;
    this.updateProjectionMatrix();
  }
  get isPerspectiveCamera() { return true; }
  updateProjectionMatrix() {
    const top = (this.near * Math.tan((this.fov * Math.PI) / 360)) / this.zoom;
    const height = 2 * top, width = this.aspect * height;
    this.projectionMatrix.makePerspective(-width / 2, width / 2, top, top - height, this.near, this.far);
    this.projectionMatrixInverse.copy(this.projectionMatrix).invert();
  }
}

export class OrthographicCamera extends Camera {
  constructor(left = -1, right = 1, top = 1, bottom = -1, near = 0.1, far = 2000) {
    super();
    this.left = left; this.right = right; this.top = top; this.bottom = bottom; this.near = near; this.far = far; this.zoom = 1;
    this.updateProjectionMatrix();
  }
  get isOrthographicCamera() { return true; }
  updateProjectionMatrix() {
    const dx = (this.right - this.left) / (2 * this.zoom), dy = (this.top - this.bottom) / (2 * this.zoom);
    const cx = (this.right + this.left) / 2, cy = (this.top + this.bottom) / 2;
    this.projectionMatrix.makeOrthographic(cx - dx, cx + dx, cy + dy, cy - dy, this.near, this.far);
    this.projectionMatrixInverse.copy(this.projectionMatrix).invert();
  }
}

// ------------------------------------------------------------------ lights
// Intensities are physical-style: a directional light of intensity I gives irradiance I on a
// surface facing it; point/spot lights fall off as 1/d^decay with a smooth cut-off at `distance`.
export class Light extends Object3D {
  constructor(color, intensity = 1) { super(); this.color = new Color(color ?? 0xffffff); this.intensity = intensity; }
  get isLight() { return true; }
}

export class HemisphereLight extends Light {
  constructor(sky, ground, intensity) {
    super(sky, intensity);
    this.groundColor = new Color(ground ?? 0xffffff);
    this.position.set(0, 1, 0);
    this.updateMatrix();
  }
  get isHemisphereLight() { return true; }
}

export class DirectionalLightShadow {
  constructor() {
    this.camera = new OrthographicCamera(-5, 5, 5, -5, 0.5, 500);
    this.mapSize = new Vector2(512, 512);
    this.bias = 0;
    this.normalBias = 0;
    this.matrix = new Matrix4(); // world -> shadow-map texture space
  }
}

export class DirectionalLight extends Light {
  constructor(color, intensity) {
    super(color, intensity);
    this.position.set(0, 1, 0);
    this.updateMatrix();
    this.target = new Object3D();
    this.shadow = new DirectionalLightShadow();
  }
  get isDirectionalLight() { return true; }
}

export class PointLight extends Light {
  constructor(color, intensity, distance = 0, decay = 2) { super(color, intensity); this.distance = distance; this.decay = decay; }
  get isPointLight() { return true; }
}

export class SpotLight extends Light {
  constructor(color, intensity, distance = 0, angle = Math.PI / 3, penumbra = 0, decay = 2) {
    super(color, intensity);
    this.distance = distance; this.angle = angle; this.penumbra = penumbra; this.decay = decay;
    this.position.set(0, 1, 0);
    this.updateMatrix();
    this.target = new Object3D();
  }
  get isSpotLight() { return true; }
}

// ------------------------------------------------------------------ textures
export class Texture extends EventDispatcher {
  constructor(image = null) {
    super();
    this.id = nextId++;
    this.image = image;
    this.wrapS = ClampToEdgeWrapping;
    this.wrapT = ClampToEdgeWrapping;
    this.magFilter = LinearFilter;
    this.minFilter = LinearMipmapLinearFilter;
    this.generateMipmaps = true;
    this.anisotropy = 1;
    this.colorSpace = LinearSRGBColorSpace;
    this.flipY = true;
    this.version = 0;
    this.userData = {};
  }
  get isTexture() { return true; }
  set needsUpdate(v) { if (v) this.version++; }
  dispose() { this.dispatchEvent({ type: 'dispose' }); }
}

export class CanvasTexture extends Texture {
  constructor(canvas) { super(canvas); this.needsUpdate = true; }
}

/** Offscreen colour (+depth) buffer. samples > 0 renders multisampled, resolved on unbind. */
export class RenderTarget extends EventDispatcher {
  constructor(width = 1, height = 1, opts = {}) {
    super();
    this.id = nextId++;
    this.width = width;
    this.height = height;
    this.samples = opts.samples || 0;
    this.type = opts.type ?? UnsignedByteType;
    this.depthBuffer = opts.depthBuffer !== false;
    this.texture = new Texture(null);
    this.texture.isRenderTargetTexture = true;
    this.texture._owner = this;
    this.texture.generateMipmaps = false;
    this.texture.minFilter = LinearFilter;
    this.texture.colorSpace = opts.colorSpace ?? LinearSRGBColorSpace;
    this.version = 0;
  }
  get isRenderTarget() { return true; }
  setSize(w, h) {
    w = Math.max(1, w | 0); h = Math.max(1, h | 0);
    if (w !== this.width || h !== this.height) { this.width = w; this.height = h; this.version++; }
  }
  dispose() { this.dispatchEvent({ type: 'dispose' }); }
}
export { RenderTarget as WebGLRenderTarget };
