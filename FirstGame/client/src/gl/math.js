// BoomGL engine — linear algebra. Column-major 4x4 / 3x3 matrices (same layout WebGL's
// uniformMatrix4fv expects), unit quaternions and Euler angles kept in sync for the scene graph.

export const DEG2RAD = Math.PI / 180;
export const RAD2DEG = 180 / Math.PI;
export const clamp = (v, a, b) => (v < a ? a : v > b ? b : v);

// ------------------------------------------------------------------ Vector2
export class Vector2 {
  constructor(x = 0, y = 0) { this.x = x; this.y = y; }
  get isVector2() { return true; }
  set(x, y) { this.x = x; this.y = y; return this; }
  setScalar(s) { this.x = this.y = s; return this; }
  clone() { return new Vector2(this.x, this.y); }
  copy(v) { this.x = v.x; this.y = v.y; return this; }
  add(v) { this.x += v.x; this.y += v.y; return this; }
  sub(v) { this.x -= v.x; this.y -= v.y; return this; }
  multiplyScalar(s) { this.x *= s; this.y *= s; return this; }
  length() { return Math.hypot(this.x, this.y); }
  lengthSq() { return this.x * this.x + this.y * this.y; }
  normalize() { const l = this.length() || 1; this.x /= l; this.y /= l; return this; }
  dot(v) { return this.x * v.x + this.y * v.y; }
  lerp(v, t) { this.x += (v.x - this.x) * t; this.y += (v.y - this.y) * t; return this; }
  distanceTo(v) { return Math.hypot(this.x - v.x, this.y - v.y); }
  equals(v) { return v.x === this.x && v.y === this.y; }
  toArray(a = [], o = 0) { a[o] = this.x; a[o + 1] = this.y; return a; }
}

// ------------------------------------------------------------------ Vector3
export class Vector3 {
  constructor(x = 0, y = 0, z = 0) { this.x = x; this.y = y; this.z = z; }
  get isVector3() { return true; }
  set(x, y, z) { this.x = x; this.y = y; this.z = z; return this; }
  setScalar(s) { this.x = this.y = this.z = s; return this; }
  setX(x) { this.x = x; return this; }
  setY(y) { this.y = y; return this; }
  setZ(z) { this.z = z; return this; }
  setComponent(i, v) { if (i === 0) this.x = v; else if (i === 1) this.y = v; else this.z = v; return this; }
  getComponent(i) { return i === 0 ? this.x : i === 1 ? this.y : this.z; }
  clone() { return new Vector3(this.x, this.y, this.z); }
  copy(v) { this.x = v.x; this.y = v.y; this.z = v.z; return this; }
  add(v) { this.x += v.x; this.y += v.y; this.z += v.z; return this; }
  addScalar(s) { this.x += s; this.y += s; this.z += s; return this; }
  addVectors(a, b) { this.x = a.x + b.x; this.y = a.y + b.y; this.z = a.z + b.z; return this; }
  addScaledVector(v, s) { this.x += v.x * s; this.y += v.y * s; this.z += v.z * s; return this; }
  sub(v) { this.x -= v.x; this.y -= v.y; this.z -= v.z; return this; }
  subScalar(s) { this.x -= s; this.y -= s; this.z -= s; return this; }
  subVectors(a, b) { this.x = a.x - b.x; this.y = a.y - b.y; this.z = a.z - b.z; return this; }
  multiply(v) { this.x *= v.x; this.y *= v.y; this.z *= v.z; return this; }
  multiplyScalar(s) { this.x *= s; this.y *= s; this.z *= s; return this; }
  multiplyVectors(a, b) { this.x = a.x * b.x; this.y = a.y * b.y; this.z = a.z * b.z; return this; }
  divide(v) { this.x /= v.x; this.y /= v.y; this.z /= v.z; return this; }
  divideScalar(s) { return this.multiplyScalar(1 / s); }
  min(v) { this.x = Math.min(this.x, v.x); this.y = Math.min(this.y, v.y); this.z = Math.min(this.z, v.z); return this; }
  max(v) { this.x = Math.max(this.x, v.x); this.y = Math.max(this.y, v.y); this.z = Math.max(this.z, v.z); return this; }
  clamp(a, b) { this.x = clamp(this.x, a.x, b.x); this.y = clamp(this.y, a.y, b.y); this.z = clamp(this.z, a.z, b.z); return this; }
  floor() { this.x = Math.floor(this.x); this.y = Math.floor(this.y); this.z = Math.floor(this.z); return this; }
  round() { this.x = Math.round(this.x); this.y = Math.round(this.y); this.z = Math.round(this.z); return this; }
  negate() { this.x = -this.x; this.y = -this.y; this.z = -this.z; return this; }
  dot(v) { return this.x * v.x + this.y * v.y + this.z * v.z; }
  lengthSq() { return this.x * this.x + this.y * this.y + this.z * this.z; }
  length() { return Math.sqrt(this.lengthSq()); }
  manhattanLength() { return Math.abs(this.x) + Math.abs(this.y) + Math.abs(this.z); }
  normalize() { return this.divideScalar(this.length() || 1); }
  setLength(l) { return this.normalize().multiplyScalar(l); }
  lerp(v, t) { this.x += (v.x - this.x) * t; this.y += (v.y - this.y) * t; this.z += (v.z - this.z) * t; return this; }
  lerpVectors(a, b, t) { this.x = a.x + (b.x - a.x) * t; this.y = a.y + (b.y - a.y) * t; this.z = a.z + (b.z - a.z) * t; return this; }
  cross(v) { return this.crossVectors(this, v); }
  crossVectors(a, b) {
    const ax = a.x, ay = a.y, az = a.z, bx = b.x, by = b.y, bz = b.z;
    this.x = ay * bz - az * by; this.y = az * bx - ax * bz; this.z = ax * by - ay * bx;
    return this;
  }
  projectOnVector(v) { const d = v.lengthSq(); if (d === 0) return this.set(0, 0, 0); return this.copy(v).multiplyScalar(v.dot(this) / d); }
  projectOnPlane(n) { const s = this.dot(n); return this.addScaledVector(n, -s); }
  reflect(n) { return this.addScaledVector(n, -2 * this.dot(n)); }
  angleTo(v) { const d = Math.sqrt(this.lengthSq() * v.lengthSq()); if (d === 0) return Math.PI / 2; return Math.acos(clamp(this.dot(v) / d, -1, 1)); }
  distanceTo(v) { return Math.sqrt(this.distanceToSquared(v)); }
  distanceToSquared(v) { const dx = this.x - v.x, dy = this.y - v.y, dz = this.z - v.z; return dx * dx + dy * dy + dz * dz; }
  applyMatrix3(m) {
    const x = this.x, y = this.y, z = this.z, e = m.elements;
    this.x = e[0] * x + e[3] * y + e[6] * z; this.y = e[1] * x + e[4] * y + e[7] * z; this.z = e[2] * x + e[5] * y + e[8] * z;
    return this;
  }
  applyMatrix4(m) {
    const x = this.x, y = this.y, z = this.z, e = m.elements;
    const w = 1 / (e[3] * x + e[7] * y + e[11] * z + e[15]);
    this.x = (e[0] * x + e[4] * y + e[8] * z + e[12]) * w;
    this.y = (e[1] * x + e[5] * y + e[9] * z + e[13]) * w;
    this.z = (e[2] * x + e[6] * y + e[10] * z + e[14]) * w;
    return this;
  }
  applyQuaternion(q) {
    const vx = this.x, vy = this.y, vz = this.z, qx = q.x, qy = q.y, qz = q.z, qw = q.w;
    const tx = 2 * (qy * vz - qz * vy), ty = 2 * (qz * vx - qx * vz), tz = 2 * (qx * vy - qy * vx);
    this.x = vx + qw * tx + qy * tz - qz * ty;
    this.y = vy + qw * ty + qz * tx - qx * tz;
    this.z = vz + qw * tz + qx * ty - qy * tx;
    return this;
  }
  applyEuler(e) { return this.applyQuaternion(_qa.setFromEuler(e)); }
  applyAxisAngle(axis, angle) { return this.applyQuaternion(_qa.setFromAxisAngle(axis, angle)); }
  /** Direction transform (ignores translation), result normalized. */
  transformDirection(m) {
    const x = this.x, y = this.y, z = this.z, e = m.elements;
    this.x = e[0] * x + e[4] * y + e[8] * z; this.y = e[1] * x + e[5] * y + e[9] * z; this.z = e[2] * x + e[6] * y + e[10] * z;
    return this.normalize();
  }
  /** World point -> normalized device coordinates. */
  project(camera) { return this.applyMatrix4(camera.matrixWorldInverse).applyMatrix4(camera.projectionMatrix); }
  unproject(camera) { return this.applyMatrix4(camera.projectionMatrixInverse).applyMatrix4(camera.matrixWorld); }
  setFromMatrixPosition(m) { const e = m.elements; this.x = e[12]; this.y = e[13]; this.z = e[14]; return this; }
  setFromMatrixColumn(m, i) { return this.fromArray(m.elements, i * 4); }
  setFromMatrixScale(m) {
    const sx = this.setFromMatrixColumn(m, 0).length(), sy = this.setFromMatrixColumn(m, 1).length(), sz = this.setFromMatrixColumn(m, 2).length();
    return this.set(sx, sy, sz);
  }
  setFromSphericalCoords(r, phi, theta) {
    const s = Math.sin(phi) * r;
    this.x = s * Math.sin(theta); this.y = Math.cos(phi) * r; this.z = s * Math.cos(theta);
    return this;
  }
  equals(v) { return v.x === this.x && v.y === this.y && v.z === this.z; }
  fromArray(a, o = 0) { this.x = a[o]; this.y = a[o + 1]; this.z = a[o + 2]; return this; }
  toArray(a = [], o = 0) { a[o] = this.x; a[o + 1] = this.y; a[o + 2] = this.z; return a; }
  *[Symbol.iterator]() { yield this.x; yield this.y; yield this.z; }
}

export class Vector4 {
  constructor(x = 0, y = 0, z = 0, w = 1) { this.x = x; this.y = y; this.z = z; this.w = w; }
  set(x, y, z, w) { this.x = x; this.y = y; this.z = z; this.w = w; return this; }
  copy(v) { this.x = v.x; this.y = v.y; this.z = v.z; this.w = v.w ?? 1; return this; }
  clone() { return new Vector4(this.x, this.y, this.z, this.w); }
}

// ------------------------------------------------------------------ Quaternion
export class Quaternion {
  constructor(x = 0, y = 0, z = 0, w = 1) { this._x = x; this._y = y; this._z = z; this._w = w; this._cb = null; }
  get isQuaternion() { return true; }
  get x() { return this._x; } set x(v) { this._x = v; this._changed(); }
  get y() { return this._y; } set y(v) { this._y = v; this._changed(); }
  get z() { return this._z; } set z(v) { this._z = v; this._changed(); }
  get w() { return this._w; } set w(v) { this._w = v; this._changed(); }
  _changed() { if (this._cb) this._cb(); }
  _onChange(cb) { this._cb = cb; return this; }
  set(x, y, z, w) { this._x = x; this._y = y; this._z = z; this._w = w; this._changed(); return this; }
  clone() { return new Quaternion(this._x, this._y, this._z, this._w); }
  copy(q) { this._x = q.x; this._y = q.y; this._z = q.z; this._w = q.w; this._changed(); return this; }
  identity() { return this.set(0, 0, 0, 1); }
  setFromEuler(e, update = true) {
    const c1 = Math.cos(e._x / 2), c2 = Math.cos(e._y / 2), c3 = Math.cos(e._z / 2);
    const s1 = Math.sin(e._x / 2), s2 = Math.sin(e._y / 2), s3 = Math.sin(e._z / 2);
    switch (e._order) {
      case 'XYZ': this._x = s1 * c2 * c3 + c1 * s2 * s3; this._y = c1 * s2 * c3 - s1 * c2 * s3; this._z = c1 * c2 * s3 + s1 * s2 * c3; this._w = c1 * c2 * c3 - s1 * s2 * s3; break;
      case 'YXZ': this._x = s1 * c2 * c3 + c1 * s2 * s3; this._y = c1 * s2 * c3 - s1 * c2 * s3; this._z = c1 * c2 * s3 - s1 * s2 * c3; this._w = c1 * c2 * c3 + s1 * s2 * s3; break;
      case 'ZXY': this._x = s1 * c2 * c3 - c1 * s2 * s3; this._y = c1 * s2 * c3 + s1 * c2 * s3; this._z = c1 * c2 * s3 + s1 * s2 * c3; this._w = c1 * c2 * c3 - s1 * s2 * s3; break;
      case 'ZYX': this._x = s1 * c2 * c3 - c1 * s2 * s3; this._y = c1 * s2 * c3 + s1 * c2 * s3; this._z = c1 * c2 * s3 - s1 * s2 * c3; this._w = c1 * c2 * c3 + s1 * s2 * s3; break;
      case 'YZX': this._x = s1 * c2 * c3 + c1 * s2 * s3; this._y = c1 * s2 * c3 + s1 * c2 * s3; this._z = c1 * c2 * s3 - s1 * s2 * c3; this._w = c1 * c2 * c3 - s1 * s2 * s3; break;
      case 'XZY': this._x = s1 * c2 * c3 - c1 * s2 * s3; this._y = c1 * s2 * c3 - s1 * c2 * s3; this._z = c1 * c2 * s3 + s1 * s2 * c3; this._w = c1 * c2 * c3 + s1 * s2 * s3; break;
    }
    if (update) this._changed();
    return this;
  }
  setFromAxisAngle(axis, angle) {
    const h = angle / 2, s = Math.sin(h);
    return this.set(axis.x * s, axis.y * s, axis.z * s, Math.cos(h));
  }
  setFromRotationMatrix(m) {
    const e = m.elements;
    const m11 = e[0], m12 = e[4], m13 = e[8], m21 = e[1], m22 = e[5], m23 = e[9], m31 = e[2], m32 = e[6], m33 = e[10];
    const tr = m11 + m22 + m33;
    if (tr > 0) {
      const s = 0.5 / Math.sqrt(tr + 1);
      this._w = 0.25 / s; this._x = (m32 - m23) * s; this._y = (m13 - m31) * s; this._z = (m21 - m12) * s;
    } else if (m11 > m22 && m11 > m33) {
      const s = 2 * Math.sqrt(1 + m11 - m22 - m33);
      this._w = (m32 - m23) / s; this._x = 0.25 * s; this._y = (m12 + m21) / s; this._z = (m13 + m31) / s;
    } else if (m22 > m33) {
      const s = 2 * Math.sqrt(1 + m22 - m11 - m33);
      this._w = (m13 - m31) / s; this._x = (m12 + m21) / s; this._y = 0.25 * s; this._z = (m23 + m32) / s;
    } else {
      const s = 2 * Math.sqrt(1 + m33 - m11 - m22);
      this._w = (m21 - m12) / s; this._x = (m13 + m31) / s; this._y = (m23 + m32) / s; this._z = 0.25 * s;
    }
    this._changed();
    return this;
  }
  /** Shortest rotation taking unit vector a onto unit vector b. */
  setFromUnitVectors(a, b) {
    let r = a.dot(b) + 1;
    if (r < 1e-8) {
      r = 0;
      if (Math.abs(a.x) > Math.abs(a.z)) { this._x = -a.y; this._y = a.x; this._z = 0; this._w = r; }
      else { this._x = 0; this._y = -a.z; this._z = a.y; this._w = r; }
    } else {
      this._x = a.y * b.z - a.z * b.y; this._y = a.z * b.x - a.x * b.z; this._z = a.x * b.y - a.y * b.x; this._w = r;
    }
    return this.normalize();
  }
  length() { return Math.hypot(this._x, this._y, this._z, this._w); }
  normalize() {
    let l = this.length();
    if (l === 0) { this._x = this._y = this._z = 0; this._w = 1; }
    else { l = 1 / l; this._x *= l; this._y *= l; this._z *= l; this._w *= l; }
    this._changed();
    return this;
  }
  invert() { this._x = -this._x; this._y = -this._y; this._z = -this._z; this._changed(); return this; } // unit quaternions: conjugate
  conjugate() { return this.invert(); }
  dot(q) { return this._x * q._x + this._y * q._y + this._z * q._z + this._w * q._w; }
  multiply(q) { return this.multiplyQuaternions(this, q); }
  premultiply(q) { return this.multiplyQuaternions(q, this); }
  multiplyQuaternions(a, b) {
    const ax = a._x, ay = a._y, az = a._z, aw = a._w, bx = b._x, by = b._y, bz = b._z, bw = b._w;
    this._x = ax * bw + aw * bx + ay * bz - az * by;
    this._y = ay * bw + aw * by + az * bx - ax * bz;
    this._z = az * bw + aw * bz + ax * by - ay * bx;
    this._w = aw * bw - ax * bx - ay * by - az * bz;
    this._changed();
    return this;
  }
  slerp(qb, t) {
    if (t === 0) return this;
    if (t === 1) return this.copy(qb);
    const x = this._x, y = this._y, z = this._z, w = this._w;
    let cos = w * qb._w + x * qb._x + y * qb._y + z * qb._z;
    if (cos < 0) { this._w = -qb._w; this._x = -qb._x; this._y = -qb._y; this._z = -qb._z; cos = -cos; }
    else this.copy(qb);
    if (cos >= 1) { this._w = w; this._x = x; this._y = y; this._z = z; return this; }
    const sq = 1 - cos * cos;
    if (sq <= Number.EPSILON) {
      const s = 1 - t;
      this._w = s * w + t * this._w; this._x = s * x + t * this._x; this._y = s * y + t * this._y; this._z = s * z + t * this._z;
      return this.normalize();
    }
    const sin = Math.sqrt(sq), half = Math.atan2(sin, cos);
    const ra = Math.sin((1 - t) * half) / sin, rb = Math.sin(t * half) / sin;
    this._w = w * ra + this._w * rb; this._x = x * ra + this._x * rb; this._y = y * ra + this._y * rb; this._z = z * ra + this._z * rb;
    this._changed();
    return this;
  }
  equals(q) { return q._x === this._x && q._y === this._y && q._z === this._z && q._w === this._w; }
}
const _qa = new Quaternion();

// ------------------------------------------------------------------ Euler
export class Euler {
  constructor(x = 0, y = 0, z = 0, order = 'XYZ') { this._x = x; this._y = y; this._z = z; this._order = order; this._cb = null; }
  get isEuler() { return true; }
  get x() { return this._x; } set x(v) { this._x = v; this._changed(); }
  get y() { return this._y; } set y(v) { this._y = v; this._changed(); }
  get z() { return this._z; } set z(v) { this._z = v; this._changed(); }
  get order() { return this._order; } set order(v) { this._order = v; this._changed(); }
  _changed() { if (this._cb) this._cb(); }
  _onChange(cb) { this._cb = cb; return this; }
  set(x, y, z, order = this._order) { this._x = x; this._y = y; this._z = z; this._order = order; this._changed(); return this; }
  clone() { return new Euler(this._x, this._y, this._z, this._order); }
  copy(e) { this._x = e._x; this._y = e._y; this._z = e._z; this._order = e._order; this._changed(); return this; }
  setFromRotationMatrix(m, order = this._order, update = true) {
    const e = m.elements;
    const m11 = e[0], m12 = e[4], m13 = e[8], m21 = e[1], m22 = e[5], m23 = e[9], m31 = e[2], m32 = e[6], m33 = e[10];
    switch (order) {
      case 'XYZ':
        this._y = Math.asin(clamp(m13, -1, 1));
        if (Math.abs(m13) < 0.9999999) { this._x = Math.atan2(-m23, m33); this._z = Math.atan2(-m12, m11); }
        else { this._x = Math.atan2(m32, m22); this._z = 0; }
        break;
      case 'YXZ':
        this._x = Math.asin(-clamp(m23, -1, 1));
        if (Math.abs(m23) < 0.9999999) { this._y = Math.atan2(m13, m33); this._z = Math.atan2(m21, m22); }
        else { this._y = Math.atan2(-m31, m11); this._z = 0; }
        break;
      case 'ZXY':
        this._x = Math.asin(clamp(m32, -1, 1));
        if (Math.abs(m32) < 0.9999999) { this._y = Math.atan2(-m31, m33); this._z = Math.atan2(-m12, m22); }
        else { this._y = 0; this._z = Math.atan2(m21, m11); }
        break;
      case 'ZYX':
        this._y = Math.asin(-clamp(m31, -1, 1));
        if (Math.abs(m31) < 0.9999999) { this._x = Math.atan2(m32, m33); this._z = Math.atan2(m21, m11); }
        else { this._x = 0; this._z = Math.atan2(-m12, m22); }
        break;
      case 'YZX':
        this._z = Math.asin(clamp(m21, -1, 1));
        if (Math.abs(m21) < 0.9999999) { this._x = Math.atan2(-m23, m22); this._y = Math.atan2(-m31, m11); }
        else { this._x = 0; this._y = Math.atan2(m13, m33); }
        break;
      case 'XZY':
        this._z = Math.asin(-clamp(m12, -1, 1));
        if (Math.abs(m12) < 0.9999999) { this._x = Math.atan2(m32, m22); this._y = Math.atan2(m13, m11); }
        else { this._x = Math.atan2(-m23, m33); this._y = 0; }
        break;
    }
    this._order = order;
    if (update) this._changed();
    return this;
  }
  setFromQuaternion(q, order, update) { return this.setFromRotationMatrix(_m4.makeRotationFromQuaternion(q), order, update); }
}

// ------------------------------------------------------------------ Matrix3
export class Matrix3 {
  constructor() { this.elements = new Float32Array([1, 0, 0, 0, 1, 0, 0, 0, 1]); }
  identity() { this.elements.set([1, 0, 0, 0, 1, 0, 0, 0, 1]); return this; }
  copy(m) { this.elements.set(m.elements); return this; }
  /** Inverse-transpose of the upper 3x3 of a 4x4 (normal matrix). */
  getNormalMatrix(m4) {
    const a = m4.elements, e = this.elements;
    const a00 = a[0], a01 = a[1], a02 = a[2], a10 = a[4], a11 = a[5], a12 = a[6], a20 = a[8], a21 = a[9], a22 = a[10];
    const b01 = a22 * a11 - a12 * a21, b11 = -a22 * a10 + a12 * a20, b21 = a21 * a10 - a11 * a20;
    let det = a00 * b01 + a01 * b11 + a02 * b21;
    if (!det) return this.identity();
    det = 1 / det;
    // inverse, then transposed while writing
    e[0] = b01 * det; e[3] = (-a22 * a01 + a02 * a21) * det; e[6] = (a12 * a01 - a02 * a11) * det;
    e[1] = b11 * det; e[4] = (a22 * a00 - a02 * a20) * det; e[7] = (-a12 * a00 + a02 * a10) * det;
    e[2] = b21 * det; e[5] = (-a21 * a00 + a01 * a20) * det; e[8] = (a11 * a00 - a01 * a10) * det;
    return this;
  }
}

// ------------------------------------------------------------------ Matrix4
export class Matrix4 {
  constructor() { this.elements = new Float32Array(16); this.elements[0] = this.elements[5] = this.elements[10] = this.elements[15] = 1; }
  get isMatrix4() { return true; }
  identity() { this.elements.set(IDENT); return this; }
  set(n11, n12, n13, n14, n21, n22, n23, n24, n31, n32, n33, n34, n41, n42, n43, n44) {
    const e = this.elements;
    e[0] = n11; e[4] = n12; e[8] = n13; e[12] = n14;
    e[1] = n21; e[5] = n22; e[9] = n23; e[13] = n24;
    e[2] = n31; e[6] = n32; e[10] = n33; e[14] = n34;
    e[3] = n41; e[7] = n42; e[11] = n43; e[15] = n44;
    return this;
  }
  clone() { return new Matrix4().copy(this); }
  copy(m) { this.elements.set(m.elements); return this; }
  fromArray(a, o = 0) { for (let i = 0; i < 16; i++) this.elements[i] = a[i + o]; return this; }
  makeBasis(x, y, z) { return this.set(x.x, y.x, z.x, 0, x.y, y.y, z.y, 0, x.z, y.z, z.z, 0, 0, 0, 0, 1); }
  makeTranslation(x, y, z) { if (x.isVector3) { z = x.z; y = x.y; x = x.x; } return this.set(1, 0, 0, x, 0, 1, 0, y, 0, 0, 1, z, 0, 0, 0, 1); }
  makeScale(x, y, z) { return this.set(x, 0, 0, 0, 0, y, 0, 0, 0, 0, z, 0, 0, 0, 0, 1); }
  makeRotationX(t) { const c = Math.cos(t), s = Math.sin(t); return this.set(1, 0, 0, 0, 0, c, -s, 0, 0, s, c, 0, 0, 0, 0, 1); }
  makeRotationY(t) { const c = Math.cos(t), s = Math.sin(t); return this.set(c, 0, s, 0, 0, 1, 0, 0, -s, 0, c, 0, 0, 0, 0, 1); }
  makeRotationZ(t) { const c = Math.cos(t), s = Math.sin(t); return this.set(c, -s, 0, 0, s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1); }
  makeRotationFromQuaternion(q) { return this.compose(_zero, q, _one); }
  makeRotationFromEuler(e) { return this.makeRotationFromQuaternion(_qa.setFromEuler(e, false)); }
  compose(p, q, s) {
    const e = this.elements;
    const x = q._x, y = q._y, z = q._z, w = q._w;
    const x2 = x + x, y2 = y + y, z2 = z + z;
    const xx = x * x2, xy = x * y2, xz = x * z2, yy = y * y2, yz = y * z2, zz = z * z2, wx = w * x2, wy = w * y2, wz = w * z2;
    const sx = s.x, sy = s.y, sz = s.z;
    e[0] = (1 - (yy + zz)) * sx; e[1] = (xy + wz) * sx; e[2] = (xz - wy) * sx; e[3] = 0;
    e[4] = (xy - wz) * sy; e[5] = (1 - (xx + zz)) * sy; e[6] = (yz + wx) * sy; e[7] = 0;
    e[8] = (xz + wy) * sz; e[9] = (yz - wx) * sz; e[10] = (1 - (xx + yy)) * sz; e[11] = 0;
    e[12] = p.x; e[13] = p.y; e[14] = p.z; e[15] = 1;
    return this;
  }
  decompose(p, q, s) {
    const e = this.elements;
    let sx = Math.hypot(e[0], e[1], e[2]);
    const sy = Math.hypot(e[4], e[5], e[6]), sz = Math.hypot(e[8], e[9], e[10]);
    if (this.determinant() < 0) sx = -sx;
    p.x = e[12]; p.y = e[13]; p.z = e[14];
    _m4.copy(this);
    const ix = 1 / sx, iy = 1 / sy, iz = 1 / sz, m = _m4.elements;
    m[0] *= ix; m[1] *= ix; m[2] *= ix; m[4] *= iy; m[5] *= iy; m[6] *= iy; m[8] *= iz; m[9] *= iz; m[10] *= iz;
    q.setFromRotationMatrix(_m4);
    s.x = sx; s.y = sy; s.z = sz;
    return this;
  }
  /** Rotation that points -Z from eye toward target (camera convention). */
  lookAt(eye, target, up) {
    const z = _v1.subVectors(eye, target);
    if (z.lengthSq() === 0) z.z = 1;
    z.normalize();
    const x = _v2.crossVectors(up, z);
    if (x.lengthSq() === 0) {
      if (Math.abs(up.z) === 1) z.x += 0.0001; else z.z += 0.0001;
      z.normalize();
      x.crossVectors(up, z);
    }
    x.normalize();
    const y = _v3.crossVectors(z, x);
    const e = this.elements;
    e[0] = x.x; e[4] = y.x; e[8] = z.x;
    e[1] = x.y; e[5] = y.y; e[9] = z.y;
    e[2] = x.z; e[6] = y.z; e[10] = z.z;
    return this;
  }
  multiply(m) { return this.multiplyMatrices(this, m); }
  premultiply(m) { return this.multiplyMatrices(m, this); }
  multiplyMatrices(a, b) {
    const ae = a.elements, be = b.elements, te = this.elements;
    const a11 = ae[0], a12 = ae[4], a13 = ae[8], a14 = ae[12], a21 = ae[1], a22 = ae[5], a23 = ae[9], a24 = ae[13];
    const a31 = ae[2], a32 = ae[6], a33 = ae[10], a34 = ae[14], a41 = ae[3], a42 = ae[7], a43 = ae[11], a44 = ae[15];
    const b11 = be[0], b12 = be[4], b13 = be[8], b14 = be[12], b21 = be[1], b22 = be[5], b23 = be[9], b24 = be[13];
    const b31 = be[2], b32 = be[6], b33 = be[10], b34 = be[14], b41 = be[3], b42 = be[7], b43 = be[11], b44 = be[15];
    te[0] = a11 * b11 + a12 * b21 + a13 * b31 + a14 * b41; te[4] = a11 * b12 + a12 * b22 + a13 * b32 + a14 * b42;
    te[8] = a11 * b13 + a12 * b23 + a13 * b33 + a14 * b43; te[12] = a11 * b14 + a12 * b24 + a13 * b34 + a14 * b44;
    te[1] = a21 * b11 + a22 * b21 + a23 * b31 + a24 * b41; te[5] = a21 * b12 + a22 * b22 + a23 * b32 + a24 * b42;
    te[9] = a21 * b13 + a22 * b23 + a23 * b33 + a24 * b43; te[13] = a21 * b14 + a22 * b24 + a23 * b34 + a24 * b44;
    te[2] = a31 * b11 + a32 * b21 + a33 * b31 + a34 * b41; te[6] = a31 * b12 + a32 * b22 + a33 * b32 + a34 * b42;
    te[10] = a31 * b13 + a32 * b23 + a33 * b33 + a34 * b43; te[14] = a31 * b14 + a32 * b24 + a33 * b34 + a34 * b44;
    te[3] = a41 * b11 + a42 * b21 + a43 * b31 + a44 * b41; te[7] = a41 * b12 + a42 * b22 + a43 * b32 + a44 * b42;
    te[11] = a41 * b13 + a42 * b23 + a43 * b33 + a44 * b43; te[15] = a41 * b14 + a42 * b24 + a43 * b34 + a44 * b44;
    return this;
  }
  determinant() {
    const e = this.elements;
    const n11 = e[0], n12 = e[4], n13 = e[8], n14 = e[12], n21 = e[1], n22 = e[5], n23 = e[9], n24 = e[13];
    const n31 = e[2], n32 = e[6], n33 = e[10], n34 = e[14], n41 = e[3], n42 = e[7], n43 = e[11], n44 = e[15];
    return n41 * (+n14 * n23 * n32 - n13 * n24 * n32 - n14 * n22 * n33 + n12 * n24 * n33 + n13 * n22 * n34 - n12 * n23 * n34)
      + n42 * (+n11 * n23 * n34 - n11 * n24 * n33 + n14 * n21 * n33 - n13 * n21 * n34 + n13 * n24 * n31 - n14 * n23 * n31)
      + n43 * (+n11 * n24 * n32 - n11 * n22 * n34 - n14 * n21 * n32 + n12 * n21 * n34 + n14 * n22 * n31 - n12 * n24 * n31)
      + n44 * (-n13 * n22 * n31 - n11 * n23 * n32 + n11 * n22 * n33 + n13 * n21 * n32 - n12 * n21 * n33 + n12 * n23 * n31);
  }
  invert() {
    const te = this.elements;
    const n11 = te[0], n21 = te[1], n31 = te[2], n41 = te[3], n12 = te[4], n22 = te[5], n32 = te[6], n42 = te[7];
    const n13 = te[8], n23 = te[9], n33 = te[10], n43 = te[11], n14 = te[12], n24 = te[13], n34 = te[14], n44 = te[15];
    const t11 = n23 * n34 * n42 - n24 * n33 * n42 + n24 * n32 * n43 - n22 * n34 * n43 - n23 * n32 * n44 + n22 * n33 * n44;
    const t12 = n14 * n33 * n42 - n13 * n34 * n42 - n14 * n32 * n43 + n12 * n34 * n43 + n13 * n32 * n44 - n12 * n33 * n44;
    const t13 = n13 * n24 * n42 - n14 * n23 * n42 + n14 * n22 * n43 - n12 * n24 * n43 - n13 * n22 * n44 + n12 * n23 * n44;
    const t14 = n14 * n23 * n32 - n13 * n24 * n32 - n14 * n22 * n33 + n12 * n24 * n33 + n13 * n22 * n34 - n12 * n23 * n34;
    const det = n11 * t11 + n21 * t12 + n31 * t13 + n41 * t14;
    if (det === 0) return this.set(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    const d = 1 / det;
    te[0] = t11 * d;
    te[1] = (n24 * n33 * n41 - n23 * n34 * n41 - n24 * n31 * n43 + n21 * n34 * n43 + n23 * n31 * n44 - n21 * n33 * n44) * d;
    te[2] = (n22 * n34 * n41 - n24 * n32 * n41 + n24 * n31 * n42 - n21 * n34 * n42 - n22 * n31 * n44 + n21 * n32 * n44) * d;
    te[3] = (n23 * n32 * n41 - n22 * n33 * n41 - n23 * n31 * n42 + n21 * n33 * n42 + n22 * n31 * n43 - n21 * n32 * n43) * d;
    te[4] = t12 * d;
    te[5] = (n13 * n34 * n41 - n14 * n33 * n41 + n14 * n31 * n43 - n11 * n34 * n43 - n13 * n31 * n44 + n11 * n33 * n44) * d;
    te[6] = (n14 * n32 * n41 - n12 * n34 * n41 - n14 * n31 * n42 + n11 * n34 * n42 + n12 * n31 * n44 - n11 * n32 * n44) * d;
    te[7] = (n12 * n33 * n41 - n13 * n32 * n41 + n13 * n31 * n42 - n11 * n33 * n42 - n12 * n31 * n43 + n11 * n32 * n43) * d;
    te[8] = t13 * d;
    te[9] = (n14 * n23 * n41 - n13 * n24 * n41 - n14 * n21 * n43 + n11 * n24 * n43 + n13 * n21 * n44 - n11 * n23 * n44) * d;
    te[10] = (n12 * n24 * n41 - n14 * n22 * n41 + n14 * n21 * n42 - n11 * n24 * n42 - n12 * n21 * n44 + n11 * n22 * n44) * d;
    te[11] = (n13 * n22 * n41 - n12 * n23 * n41 - n13 * n21 * n42 + n11 * n23 * n42 + n12 * n21 * n43 - n11 * n22 * n43) * d;
    te[12] = t14 * d;
    te[13] = (n13 * n24 * n31 - n14 * n23 * n31 + n14 * n21 * n33 - n11 * n24 * n33 - n13 * n21 * n34 + n11 * n23 * n34) * d;
    te[14] = (n14 * n22 * n31 - n12 * n24 * n31 - n14 * n21 * n32 + n11 * n24 * n32 + n12 * n21 * n34 - n11 * n22 * n34) * d;
    te[15] = (n12 * n23 * n31 - n13 * n22 * n31 + n13 * n21 * n32 - n11 * n23 * n32 - n12 * n21 * n33 + n11 * n22 * n33) * d;
    return this;
  }
  getMaxScaleOnAxis() {
    const e = this.elements;
    return Math.sqrt(Math.max(e[0] * e[0] + e[1] * e[1] + e[2] * e[2], e[4] * e[4] + e[5] * e[5] + e[6] * e[6], e[8] * e[8] + e[9] * e[9] + e[10] * e[10]));
  }
  /** OpenGL clip space (z in -1..1). */
  makePerspective(left, right, top, bottom, near, far) {
    const e = this.elements;
    const x = (2 * near) / (right - left), y = (2 * near) / (top - bottom);
    const a = (right + left) / (right - left), b = (top + bottom) / (top - bottom);
    const c = -(far + near) / (far - near), d = (-2 * far * near) / (far - near);
    e[0] = x; e[4] = 0; e[8] = a; e[12] = 0;
    e[1] = 0; e[5] = y; e[9] = b; e[13] = 0;
    e[2] = 0; e[6] = 0; e[10] = c; e[14] = d;
    e[3] = 0; e[7] = 0; e[11] = -1; e[15] = 0;
    return this;
  }
  makeOrthographic(left, right, top, bottom, near, far) {
    const e = this.elements;
    const w = 1 / (right - left), h = 1 / (top - bottom), p = 1 / (far - near);
    e[0] = 2 * w; e[4] = 0; e[8] = 0; e[12] = -(right + left) * w;
    e[1] = 0; e[5] = 2 * h; e[9] = 0; e[13] = -(top + bottom) * h;
    e[2] = 0; e[6] = 0; e[10] = -2 * p; e[14] = -(far + near) * p;
    e[3] = 0; e[7] = 0; e[11] = 0; e[15] = 1;
    return this;
  }
}
const IDENT = new Float32Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]);
const _m4 = new Matrix4();
const _v1 = new Vector3(), _v2 = new Vector3(), _v3 = new Vector3();
const _zero = new Vector3(0, 0, 0), _one = new Vector3(1, 1, 1);

// ------------------------------------------------------------------ Color
// Stored in LINEAR RGB (the space lighting happens in). Hex values and CSS strings are sRGB
// and get decoded on the way in / encoded on the way out.
export const srgbToLinear = (c) => (c < 0.04045 ? c * 0.0773993808 : Math.pow(c * 0.9478672986 + 0.0521327014, 2.4));
export const linearToSrgb = (c) => (c < 0.0031308 ? c * 12.92 : 1.055 * Math.pow(c, 0.41666) - 0.055);

export class Color {
  constructor(r, g, b) {
    this.r = 1; this.g = 1; this.b = 1;
    if (g === undefined && b === undefined) { if (r !== undefined) this.set(r); }
    else this.setRGB(r, g, b);
  }
  get isColor() { return true; }
  set(v) {
    if (v && v.isColor) this.copy(v);
    else if (typeof v === 'number') this.setHex(v);
    else if (typeof v === 'string') this.setStyle(v);
    return this;
  }
  setHex(hex) {
    hex = Math.floor(hex);
    this.r = srgbToLinear(((hex >> 16) & 255) / 255);
    this.g = srgbToLinear(((hex >> 8) & 255) / 255);
    this.b = srgbToLinear((hex & 255) / 255);
    return this;
  }
  /** Linear components. */
  setRGB(r, g, b) { this.r = r; this.g = g; this.b = b; return this; }
  setScalar(s) { this.r = this.g = this.b = s; return this; }
  /** HSL in sRGB space (0..1 each). */
  setHSL(h, s, l) {
    h = ((h % 1) + 1) % 1; s = clamp(s, 0, 1); l = clamp(l, 0, 1);
    const hue = (p, q, t) => { if (t < 0) t += 1; if (t > 1) t -= 1; if (t < 1 / 6) return p + (q - p) * 6 * t; if (t < 1 / 2) return q; if (t < 2 / 3) return p + (q - p) * 6 * (2 / 3 - t); return p; };
    let r, g, b;
    if (s === 0) r = g = b = l;
    else { const q = l <= 0.5 ? l * (1 + s) : l + s - l * s, p = 2 * l - q; r = hue(p, q, h + 1 / 3); g = hue(p, q, h); b = hue(p, q, h - 1 / 3); }
    this.r = srgbToLinear(r); this.g = srgbToLinear(g); this.b = srgbToLinear(b);
    return this;
  }
  setStyle(s) {
    s = s.trim();
    let m;
    if ((m = /^#([0-9a-f]+)$/i.exec(s))) {
      const h = m[1];
      if (h.length === 3) return this.setHex(parseInt(h[0] + h[0] + h[1] + h[1] + h[2] + h[2], 16));
      return this.setHex(parseInt(h.slice(0, 6), 16));
    }
    if ((m = /^rgba?\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)/i.exec(s))) {
      this.r = srgbToLinear(Math.min(255, +m[1]) / 255); this.g = srgbToLinear(Math.min(255, +m[2]) / 255); this.b = srgbToLinear(Math.min(255, +m[3]) / 255);
      return this;
    }
    const named = { white: 0xffffff, black: 0x000000, red: 0xff0000, green: 0x008000, blue: 0x0000ff, yellow: 0xffff00, orange: 0xffa500, cyan: 0x00ffff, magenta: 0xff00ff, gray: 0x808080, grey: 0x808080 };
    if (named[s.toLowerCase()] !== undefined) return this.setHex(named[s.toLowerCase()]);
    console.warn('Color: unknown style', s);
    return this;
  }
  clone() { return new Color().copy(this); }
  copy(c) { this.r = c.r; this.g = c.g; this.b = c.b; return this; }
  getHex() {
    return (Math.round(clamp(linearToSrgb(this.r), 0, 1) * 255) << 16) | (Math.round(clamp(linearToSrgb(this.g), 0, 1) * 255) << 8) | Math.round(clamp(linearToSrgb(this.b), 0, 1) * 255);
  }
  getHexString() { return this.getHex().toString(16).padStart(6, '0'); }
  getStyle() { return '#' + this.getHexString(); }
  add(c) { this.r += c.r; this.g += c.g; this.b += c.b; return this; }
  multiply(c) { this.r *= c.r; this.g *= c.g; this.b *= c.b; return this; }
  multiplyScalar(s) { this.r *= s; this.g *= s; this.b *= s; return this; }
  lerp(c, t) { this.r += (c.r - this.r) * t; this.g += (c.g - this.g) * t; this.b += (c.b - this.b) * t; return this; }
  lerpColors(a, b, t) { this.r = a.r + (b.r - a.r) * t; this.g = a.g + (b.g - a.g) * t; this.b = a.b + (b.b - a.b) * t; return this; }
  offsetHSL(h, s, l) {
    // operate in sRGB HSL like a colour picker would
    const r = linearToSrgb(this.r), g = linearToSrgb(this.g), b = linearToSrgb(this.b);
    const max = Math.max(r, g, b), min = Math.min(r, g, b);
    let hh = 0, ss = 0; const ll = (min + max) / 2;
    if (min !== max) {
      const d = max - min;
      ss = ll <= 0.5 ? d / (max + min) : d / (2 - max - min);
      hh = max === r ? (g - b) / d + (g < b ? 6 : 0) : max === g ? (b - r) / d + 2 : (r - g) / d + 4;
      hh /= 6;
    }
    return this.setHSL(hh + h, ss + s, ll + l);
  }
  equals(c) { return c.r === this.r && c.g === this.g && c.b === this.b; }
  toArray(a = [], o = 0) { a[o] = this.r; a[o + 1] = this.g; a[o + 2] = this.b; return a; }
}

// ------------------------------------------------------------------ Box3 / Sphere / Plane / Frustum
export class Box3 {
  constructor(min = new Vector3(Infinity, Infinity, Infinity), max = new Vector3(-Infinity, -Infinity, -Infinity)) { this.min = min; this.max = max; }
  makeEmpty() { this.min.set(Infinity, Infinity, Infinity); this.max.set(-Infinity, -Infinity, -Infinity); return this; }
  isEmpty() { return this.max.x < this.min.x || this.max.y < this.min.y || this.max.z < this.min.z; }
  expandByPoint(p) { this.min.min(p); this.max.max(p); return this; }
  setFromArray(a) {
    this.makeEmpty();
    for (let i = 0; i < a.length; i += 3) this.expandByPoint(_v1.fromArray(a, i));
    return this;
  }
  setFromBufferAttribute(attr) {
    this.makeEmpty();
    for (let i = 0; i < attr.count; i++) this.expandByPoint(_v1.set(attr.getX(i), attr.getY(i), attr.getZ(i)));
    return this;
  }
  /** Bounds of every mesh under obj, in world space (corners of each geometry's local box). */
  setFromObject(obj) {
    this.makeEmpty();
    obj.updateMatrixWorld(true);
    obj.traverse((o) => {
      const g = o.geometry;
      if (!g || !g.attributes?.position) return;
      if (!g.boundingBox) g.computeBoundingBox();
      const b = g.boundingBox;
      if (b.isEmpty()) return;
      for (let i = 0; i < 8; i++) {
        _v2.set(i & 1 ? b.max.x : b.min.x, i & 2 ? b.max.y : b.min.y, i & 4 ? b.max.z : b.min.z).applyMatrix4(o.matrixWorld);
        this.expandByPoint(_v2);
      }
    });
    return this;
  }
  getSize(t = new Vector3()) { return this.isEmpty() ? t.set(0, 0, 0) : t.subVectors(this.max, this.min); }
  getCenter(t = new Vector3()) { return this.isEmpty() ? t.set(0, 0, 0) : t.addVectors(this.min, this.max).multiplyScalar(0.5); }
  clone() { return new Box3(this.min.clone(), this.max.clone()); }
  copy(b) { this.min.copy(b.min); this.max.copy(b.max); return this; }
  containsPoint(p) { return p.x >= this.min.x && p.x <= this.max.x && p.y >= this.min.y && p.y <= this.max.y && p.z >= this.min.z && p.z <= this.max.z; }
}

export class Sphere {
  constructor(center = new Vector3(), radius = -1) { this.center = center; this.radius = radius; }
  copy(s) { this.center.copy(s.center); this.radius = s.radius; return this; }
  applyMatrix4(m) { this.center.applyMatrix4(m); this.radius *= m.getMaxScaleOnAxis(); return this; }
}

export class Plane {
  constructor(normal = new Vector3(1, 0, 0), constant = 0) { this.normal = normal; this.constant = constant; }
  setComponents(x, y, z, w) {
    this.normal.set(x, y, z);
    const inv = 1 / this.normal.length();
    this.normal.multiplyScalar(inv); this.constant = w * inv;
    return this;
  }
  distanceToPoint(p) { return this.normal.dot(p) + this.constant; }
}

/** Six clip planes extracted from a view-projection matrix (Gribb/Hartmann). */
export class Frustum {
  constructor() { this.planes = [new Plane(), new Plane(), new Plane(), new Plane(), new Plane(), new Plane()]; }
  setFromProjectionMatrix(m) {
    const e = m.elements, p = this.planes;
    const m0 = e[0], m1 = e[1], m2 = e[2], m3 = e[3], m4 = e[4], m5 = e[5], m6 = e[6], m7 = e[7];
    const m8 = e[8], m9 = e[9], m10 = e[10], m11 = e[11], m12 = e[12], m13 = e[13], m14 = e[14], m15 = e[15];
    p[0].setComponents(m3 - m0, m7 - m4, m11 - m8, m15 - m12);
    p[1].setComponents(m3 + m0, m7 + m4, m11 + m8, m15 + m12);
    p[2].setComponents(m3 + m1, m7 + m5, m11 + m9, m15 + m13);
    p[3].setComponents(m3 - m1, m7 - m5, m11 - m9, m15 - m13);
    p[4].setComponents(m3 - m2, m7 - m6, m11 - m10, m15 - m14);
    p[5].setComponents(m3 + m2, m7 + m6, m11 + m10, m15 + m14);
    return this;
  }
  intersectsSphere(s) {
    for (let i = 0; i < 6; i++) if (this.planes[i].distanceToPoint(s.center) < -s.radius) return false;
    return true;
  }
}

export const MathUtils = {
  DEG2RAD, RAD2DEG, clamp,
  lerp: (a, b, t) => a + (b - a) * t,
  degToRad: (d) => d * DEG2RAD,
  radToDeg: (r) => r * RAD2DEG,
  smoothstep: (x, a, b) => { if (x <= a) return 0; if (x >= b) return 1; x = (x - a) / (b - a); return x * x * (3 - 2 * x); },
};
