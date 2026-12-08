// BoomGL engine — material descriptions. A material is just parameters + render state; the
// renderer picks (and compiles once) the GLSL program that matches them.
import { Color } from './math.js';
import { EventDispatcher } from './core.js';
import { FrontSide, NormalBlending } from './constants.js';

let nextId = 1;

export class Material extends EventDispatcher {
  constructor() {
    super();
    this.id = nextId++;
    this.type = 'material';
    this.side = FrontSide;
    this.transparent = false;
    this.opacity = 1;
    this.depthTest = true;
    this.depthWrite = true;
    this.blending = NormalBlending;
    this.polygonOffset = false;
    this.polygonOffsetFactor = 0;
    this.polygonOffsetUnits = 0;
    this.visible = true;
    this.vertexColors = false;
    this.fog = true;
    this.toneMapped = true;
    this.userData = {};
    this.version = 0;
  }
  get isMaterial() { return true; }
  set needsUpdate(v) { if (v) this.version++; }
  setValues(params = {}) {
    for (const [k, v] of Object.entries(params)) {
      if (v === undefined) continue;
      if (this[k] && this[k].isColor) this[k].set(v);
      else this[k] = v;
    }
    return this;
  }
  copy(src) {
    for (const k of Object.keys(src)) {
      if (k === 'id' || k.startsWith('_')) continue;
      const v = src[k];
      if (v && v.isColor) this[k] = v.clone();
      else if (k === 'userData') this[k] = { ...v };
      else this[k] = v;
    }
    return this;
  }
  clone() { return new this.constructor().copy(this); }
  dispose() { this.dispatchEvent({ type: 'dispose' }); }
}

/** Lit surface: metal/roughness BRDF with optional colour map, alpha map and emissive glow. */
export class MeshStandardMaterial extends Material {
  constructor(params) {
    super();
    this.type = 'standard';
    this.color = new Color(0xffffff);
    this.roughness = 1;
    this.metalness = 0;
    this.map = null;
    this.alphaMap = null;
    this.emissive = new Color(0x000000);
    this.emissiveIntensity = 1;
    this.flatShading = false;
    this.setValues(params);
  }
  get isMeshStandardMaterial() { return true; }
}

/** Unlit surface: colour (x map x vertex colour), unaffected by lights. */
export class MeshBasicMaterial extends Material {
  constructor(params) {
    super();
    this.type = 'basic';
    this.color = new Color(0xffffff);
    this.map = null;
    this.alphaMap = null;
    this.setValues(params);
  }
  get isMeshBasicMaterial() { return true; }
}

export class PointsMaterial extends Material {
  constructor(params) {
    super();
    this.type = 'points';
    this.color = new Color(0xffffff);
    this.size = 1;
    this.sizeAttenuation = true;
    this.setValues(params);
  }
  get isPointsMaterial() { return true; }
}

export class LineBasicMaterial extends Material {
  constructor(params) {
    super();
    this.type = 'line';
    this.color = new Color(0xffffff);
    this.linewidth = 1;
    this.setValues(params);
  }
  get isLineBasicMaterial() { return true; }
}

export class LineDashedMaterial extends LineBasicMaterial {
  constructor(params) {
    super();
    this.type = 'dashed';
    this.dashSize = 3;
    this.gapSize = 1;
    this.scale = 1;
    this.setValues(params);
  }
  get isLineDashedMaterial() { return true; }
}

/**
 * Custom GLSL. The engine prepends `#version 300 es`, precision and its standard uniforms
 * (modelMatrix, modelViewMatrix, projectionMatrix, viewMatrix, normalMatrix, cameraPosition);
 * the vertex shader declares its own `in` attributes (position, normal, uv, color) and the
 * fragment shader writes `fragColor`, optionally through toneMap() / outputColor().
 * `uniforms` is { name: { value } }: numbers, Vector2/3, Color, Matrix3/4 and textures.
 */
export class ShaderMaterial extends Material {
  constructor(params) {
    super();
    this.type = 'shader';
    this.uniforms = {};
    this.vertexShader = '';
    this.fragmentShader = '';
    this.defines = {};
    this.fog = false;
    this.setValues(params);
  }
  get isShaderMaterial() { return true; }
}
