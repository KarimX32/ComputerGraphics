// BoomGL engine — the WebGL2 renderer. Walks a scene graph, culls against the camera
// frustum, sorts (opaque front-to-back by program, transparent back-to-front), renders the
// sun's shadow map, then issues one draw call per visible mesh with cached GPU state.
import { Matrix3, Matrix4, Vector3, Color, Frustum, Sphere, linearToSrgb } from './math.js';
import { OrthographicCamera } from './core.js';
import {
  FrontSide, BackSide, DoubleSide, NoBlending, NormalBlending, AdditiveBlending,
  SRGBColorSpace, NoToneMapping, ACESFilmicToneMapping, PCFShadowMap, RepeatWrapping,
  LinearFilter, LinearMipmapLinearFilter, HalfFloatType,
} from './constants.js';
import {
  ATTRIB, MAX_DIR, MAX_POINT, MAX_SPOT, MAX_HEMI, vertexPrelude, fragmentPrelude,
  STANDARD_VERT, STANDARD_FRAG, BASIC_VERT, BASIC_FRAG, POINTS_VERT, POINTS_FRAG,
  LINE_VERT, LINE_FRAG, DEPTH_VERT, DEPTH_FRAG,
} from './glsl.js';

const UNIT_SHADOW = 0, UNIT_MAP = 1, UNIT_ALPHA = 2, UNIT_CUSTOM = 3;
const SHADOW_BIAS = new Matrix4().set(0.5, 0, 0, 0.5, 0, 0.5, 0, 0.5, 0, 0, 0.5, 0.5, 0, 0, 0, 1);

const _projView = new Matrix4(), _mv = new Matrix4(), _nm = new Matrix3(), _nw = new Matrix3();
const _frustum = new Frustum(), _sphere = new Sphere(), _v = new Vector3(), _v2 = new Vector3();
const _clear = new Color();

export class WebGLRenderer {
  constructor(params = {}) {
    const canvas = params.canvas || document.createElement('canvas');
    this.domElement = canvas;
    const gl = canvas.getContext('webgl2', {
      alpha: !!params.alpha, antialias: !!params.antialias, depth: true, stencil: !!params.stencil,
      premultipliedAlpha: true, preserveDrawingBuffer: !!params.preserveDrawingBuffer,
      powerPreference: params.powerPreference || 'default',
    });
    if (!gl) throw new Error('WebGL2 (OpenGL ES 3.0) is required');
    this.gl = gl;
    this.extColorFloat = gl.getExtension('EXT_color_buffer_float');
    this.extAniso = gl.getExtension('EXT_texture_filter_anisotropic');
    const maxAniso = this.extAniso ? gl.getParameter(this.extAniso.MAX_TEXTURE_MAX_ANISOTROPY_EXT) : 1;
    this.capabilities = { getMaxAnisotropy: () => maxAniso, maxSamples: gl.getParameter(gl.MAX_SAMPLES) };

    this.shadowMap = { enabled: false, type: PCFShadowMap };
    this.outputColorSpace = SRGBColorSpace;
    this.toneMapping = NoToneMapping;
    this.toneMappingExposure = 1;
    this.autoClear = true;
    this.info = { render: { calls: 0, triangles: 0, points: 0, lines: 0, frame: 0 }, memory: { geometries: 0, textures: 0 }, programs: 0 };
    this._frameDone = true;

    this._pixelRatio = 1;
    this._width = canvas.width;
    this._height = canvas.height;
    this._clearColor = new Color(0x000000);
    this._clearAlpha = 1;
    this._target = null;
    this._msaaDirty = null;

    this._geos = new WeakMap();
    this._texs = new WeakMap();
    this._rts = new WeakMap();
    this._shadowMaps = new WeakMap();
    this._matProgs = new WeakMap();
    this._programs = new Map();
    this._depthProgram = null;
    this._renderId = 0;
    this._lights = this._makeLightState();

    // dispose hooks (one per renderer, so two canvases can share the same scene objects)
    this._onGeoDispose = (e) => this._freeGeometry(e.target);
    this._onTexDispose = (e) => this._freeTexture(e.target);
    this._onRtDispose = (e) => this._freeTarget(e.target);

    this._opaque = [];
    this._transparent = [];
    this._lightList = [];
    this._casters = [];

    // GL state cache
    this._s = { program: null, vao: null, blend: -1, depthTest: null, depthWrite: null, cull: -1, flip: null, poly: null, polyF: 0, polyU: 0, fb: undefined };
    gl.enable(gl.DEPTH_TEST);
    gl.depthFunc(gl.LEQUAL);
    gl.frontFace(gl.CCW);
    gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL, gl.NONE);
    gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);

    // 1x1 white texture for samplers that have nothing bound yet
    this._white = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, this._white);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([255, 255, 255, 255]));
  }

  getContext() { return this.gl; }
  dispose() { this.gl.getExtension('WEBGL_lose_context')?.loseContext(); }

  // ---------------------------------------------------------------- size / clear
  setPixelRatio(r) { this._pixelRatio = r; this.setSize(this._width, this._height, false); }
  getPixelRatio() { return this._pixelRatio; }
  setSize(w, h, updateStyle = true) {
    this._width = w; this._height = h;
    const c = this.domElement;
    c.width = Math.max(1, Math.floor(w * this._pixelRatio));
    c.height = Math.max(1, Math.floor(h * this._pixelRatio));
    if (updateStyle) { c.style.width = w + 'px'; c.style.height = h + 'px'; }
  }
  getSize(t) { return t.set(this._width, this._height); }
  getDrawingBufferSize(t) { return t.set(this.domElement.width, this.domElement.height); }
  setClearColor(c, a = 1) { this._clearColor.set(c); this._clearAlpha = a; }
  getClearColor(t) { return t.copy(this._clearColor); }
  getClearAlpha() { return this._clearAlpha; }

  clear(color = true, depth = true) {
    const gl = this.gl;
    let bits = 0;
    if (color) {
      const c = this._clearColor, screen = this._target === null && this.outputColorSpace === SRGBColorSpace;
      gl.clearColor(screen ? linearToSrgb(c.r) : c.r, screen ? linearToSrgb(c.g) : c.g, screen ? linearToSrgb(c.b) : c.b, this._clearAlpha);
      bits |= gl.COLOR_BUFFER_BIT;
    }
    if (depth) { this._depthMask(true); bits |= gl.DEPTH_BUFFER_BIT; }
    if (bits) gl.clear(bits);
  }
  clearDepth() { this.clear(false, true); }
  clearColor() { this.clear(true, false); }

  // ---------------------------------------------------------------- render targets
  getRenderTarget() { return this._target; }
  setRenderTarget(rt) {
    this._resolve();
    this._target = rt || null;
    const gl = this.gl;
    if (rt) {
      const r = this._renderTarget(rt);
      this._bindFb(r.msFb || r.fb);
      gl.viewport(0, 0, rt.width, rt.height);
      if (r.msFb) this._msaaDirty = r;
    } else {
      this._bindFb(null);
      gl.viewport(0, 0, this.domElement.width, this.domElement.height);
    }
  }

  _bindFb(fb) { if (this._s.fb !== fb) { this.gl.bindFramebuffer(this.gl.FRAMEBUFFER, fb); this._s.fb = fb; } }

  /** Copy a multisampled target into its sampleable texture (MSAA resolve). */
  _resolve() {
    const r = this._msaaDirty;
    if (!r) return;
    this._msaaDirty = null;
    const gl = this.gl;
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER, r.msFb);
    gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER, r.fb);
    gl.blitFramebuffer(0, 0, r.w, r.h, 0, 0, r.w, r.h, gl.COLOR_BUFFER_BIT, gl.NEAREST);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    this._s.fb = null;
  }

  _renderTarget(rt) {
    const gl = this.gl;
    let r = this._rts.get(rt);
    if (r && r.version === rt.version) return r;
    if (r) this._freeTarget(rt, true);
    else rt.addEventListener('dispose', this._onRtDispose);
    const w = rt.width, h = rt.height;
    const half = rt.type === HalfFloatType && this.extColorFloat;
    const fmt = half ? gl.RGBA16F : gl.RGBA8;
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texStorage2D(gl.TEXTURE_2D, 1, fmt, w, h);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    const fb = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, fb);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
    r = { version: rt.version, w, h, tex, fb, msFb: null, rbs: [] };
    const samples = Math.min(rt.samples || 0, this.capabilities.maxSamples);
    if (samples > 0) {
      r.msFb = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, r.msFb);
      const color = gl.createRenderbuffer();
      gl.bindRenderbuffer(gl.RENDERBUFFER, color);
      gl.renderbufferStorageMultisample(gl.RENDERBUFFER, samples, fmt, w, h);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.RENDERBUFFER, color);
      r.rbs.push(color);
      if (rt.depthBuffer) {
        const depth = gl.createRenderbuffer();
        gl.bindRenderbuffer(gl.RENDERBUFFER, depth);
        gl.renderbufferStorageMultisample(gl.RENDERBUFFER, samples, gl.DEPTH_COMPONENT24, w, h);
        gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, depth);
        r.rbs.push(depth);
      }
    } else if (rt.depthBuffer) {
      const depth = gl.createRenderbuffer();
      gl.bindRenderbuffer(gl.RENDERBUFFER, depth);
      gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH_COMPONENT24, w, h);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, depth);
      r.rbs.push(depth);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    this._s.fb = null;
    this._rts.set(rt, r);
    return r;
  }

  _freeTarget(rt, keepListener) {
    const r = this._rts.get(rt);
    if (!r) return;
    const gl = this.gl;
    gl.deleteTexture(r.tex);
    gl.deleteFramebuffer(r.fb);
    if (r.msFb) gl.deleteFramebuffer(r.msFb);
    for (const rb of r.rbs) gl.deleteRenderbuffer(rb);
    if (this._msaaDirty === r) this._msaaDirty = null;
    this._rts.delete(rt);
    if (!keepListener) rt.removeEventListener('dispose', this._onRtDispose);
  }

  // ---------------------------------------------------------------- geometry upload
  _geometry(geo) {
    const gl = this.gl;
    let g = this._geos.get(geo);
    if (!g) {
      g = { vao: gl.createVertexArray(), buffers: {}, index: null };
      this._geos.set(geo, g);
      geo.addEventListener('dispose', this._onGeoDispose);
      this.info.memory.geometries++;
    }
    if (this._s.vao !== g.vao) { gl.bindVertexArray(g.vao); this._s.vao = g.vao; }
    for (const name in ATTRIB) {
      const attr = geo.attributes[name];
      let b = g.buffers[name];
      if (!attr) {
        if (b) { gl.deleteBuffer(b.buf); delete g.buffers[name]; gl.disableVertexAttribArray(ATTRIB[name]); }
        continue;
      }
      if (b && b.attr !== attr) { gl.deleteBuffer(b.buf); b = null; }
      if (!b) { b = { buf: gl.createBuffer(), attr, version: -1, bytes: 0 }; g.buffers[name] = b; }
      if (b.version !== attr.version) {
        gl.bindBuffer(gl.ARRAY_BUFFER, b.buf);
        if (b.bytes === attr.array.byteLength) gl.bufferSubData(gl.ARRAY_BUFFER, 0, attr.array);
        else { gl.bufferData(gl.ARRAY_BUFFER, attr.array, b.version >= 0 || attr.dynamic ? gl.DYNAMIC_DRAW : gl.STATIC_DRAW); b.bytes = attr.array.byteLength; }
        if (b.version < 0) {
          gl.enableVertexAttribArray(ATTRIB[name]);
          gl.vertexAttribPointer(ATTRIB[name], attr.itemSize, glType(gl, attr.array), attr.normalized, 0, 0);
        }
        b.version = attr.version;
      }
    }
    const idx = geo.index;
    if (idx) {
      if (!g.index || g.index.attr !== idx) {
        if (g.index) gl.deleteBuffer(g.index.buf);
        g.index = { buf: gl.createBuffer(), attr: idx, version: -1, type: idx.array instanceof Uint32Array ? gl.UNSIGNED_INT : gl.UNSIGNED_SHORT, bytesPer: idx.array.BYTES_PER_ELEMENT };
      }
      if (g.index.version !== idx.version) {
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, g.index.buf);
        gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, idx.array, gl.STATIC_DRAW);
        g.index.version = idx.version;
      }
    } else if (g.index) { gl.deleteBuffer(g.index.buf); g.index = null; }
    return g;
  }

  _freeGeometry(geo) {
    const g = this._geos.get(geo);
    if (!g) return;
    const gl = this.gl;
    for (const b of Object.values(g.buffers)) gl.deleteBuffer(b.buf);
    if (g.index) gl.deleteBuffer(g.index.buf);
    if (this._s.vao === g.vao) { gl.bindVertexArray(null); this._s.vao = null; }
    gl.deleteVertexArray(g.vao);
    this._geos.delete(geo);
    geo.removeEventListener('dispose', this._onGeoDispose);
    this.info.memory.geometries--;
  }

  // ---------------------------------------------------------------- textures
  _bindTexture(tex, unit) {
    const gl = this.gl;
    gl.activeTexture(gl.TEXTURE0 + unit);
    if (!tex) { gl.bindTexture(gl.TEXTURE_2D, this._white); return; }
    if (tex.isRenderTargetTexture) {
      // sample the colour buffer of the render target that owns this texture
      const rt = tex._owner;
      const r = rt && (this._rts.get(rt) || this._renderTarget(rt));
      gl.activeTexture(gl.TEXTURE0 + unit);
      gl.bindTexture(gl.TEXTURE_2D, r ? r.tex : this._white);
      return;
    }
    let t = this._texs.get(tex);
    if (!t) {
      t = { handle: gl.createTexture(), version: -1 };
      this._texs.set(tex, t);
      tex.addEventListener('dispose', this._onTexDispose);
      this.info.memory.textures++;
    }
    gl.bindTexture(gl.TEXTURE_2D, t.handle);
    if (t.version !== tex.version && tex.image) {
      const srgb = tex.colorSpace === SRGBColorSpace;
      gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, tex.flipY);
      gl.texImage2D(gl.TEXTURE_2D, 0, srgb ? gl.SRGB8_ALPHA8 : gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, tex.image);
      const wrap = (w) => (w === RepeatWrapping ? gl.REPEAT : gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, wrap(tex.wrapS));
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, wrap(tex.wrapT));
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      const mips = tex.generateMipmaps && tex.minFilter === LinearMipmapLinearFilter;
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, mips ? gl.LINEAR_MIPMAP_LINEAR : tex.minFilter === LinearFilter ? gl.LINEAR : gl.LINEAR);
      if (mips) gl.generateMipmap(gl.TEXTURE_2D);
      if (this.extAniso && tex.anisotropy > 1) gl.texParameterf(gl.TEXTURE_2D, this.extAniso.TEXTURE_MAX_ANISOTROPY_EXT, Math.min(tex.anisotropy, this.capabilities.getMaxAnisotropy()));
      t.version = tex.version;
    }
  }

  _freeTexture(tex) {
    const t = this._texs.get(tex);
    if (!t) return;
    this.gl.deleteTexture(t.handle);
    this._texs.delete(tex);
    tex.removeEventListener('dispose', this._onTexDispose);
    this.info.memory.textures--;
  }

  // ---------------------------------------------------------------- programs
  _compile(type, src) {
    const gl = this.gl;
    const sh = gl.createShader(type);
    gl.shaderSource(sh, src);
    gl.compileShader(sh);
    if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) {
      const log = gl.getShaderInfoLog(sh);
      const numbered = src.split('\n').map((l, i) => `${String(i + 1).padStart(4)}: ${l}`).join('\n');
      console.error(`GLSL ${type === gl.VERTEX_SHADER ? 'vertex' : 'fragment'} shader failed:\n${log}\n${numbered}`);
      throw new Error('Shader compile error: ' + log);
    }
    return sh;
  }

  _link(vs, fs) {
    const gl = this.gl;
    const p = gl.createProgram();
    gl.attachShader(p, this._compile(gl.VERTEX_SHADER, vs));
    gl.attachShader(p, this._compile(gl.FRAGMENT_SHADER, fs));
    for (const [name, slot] of Object.entries(ATTRIB)) gl.bindAttribLocation(p, slot, name);
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error('Program link error: ' + gl.getProgramInfoLog(p));
    const uniforms = new Map();
    const n = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS);
    for (let i = 0; i < n; i++) {
      const info = gl.getActiveUniform(p, i);
      const name = info.name.replace(/\[0\]$/, '');
      uniforms.set(name, { loc: gl.getUniformLocation(p, info.name), type: info.type, size: info.size });
    }
    this.info.programs++;
    return { program: p, uniforms, id: this.info.programs, renderId: -1, lightId: -1 };
  }

  /** Program for a material in the current context (variant chosen by feature bits). */
  _program(mat, obj, ctx) {
    const geo = obj.geometry;
    const vcol = !!(mat.vertexColors && geo.attributes.color);
    const fog = !!(mat.fog && ctx.fog);
    const toScreen = this._target === null;
    const tone = toScreen && this.toneMapping === ACESFilmicToneMapping && mat.toneMapped;
    const srgb = toScreen && this.outputColorSpace === SRGBColorSpace;
    const t = mat.type;
    const lit = t === 'standard';
    let bits = (vcol ? 1 : 0) | (fog ? 2 : 0) | (tone ? 4 : 0) | (srgb ? 8 : 0)
      | (mat.map ? 16 : 0) | (mat.alphaMap ? 32 : 0) | (lit && ctx.shadow ? 64 : 0)
      | (mat.side << 7) | (mat.flatShading ? 512 : 0) | (mat.sizeAttenuation ? 1024 : 0);
    let cache = this._matProgs.get(mat);
    if (!cache || cache.version !== mat.version) { cache = { version: mat.version, map: new Map() }; this._matProgs.set(mat, cache); }
    let prog = cache.map.get(bits);
    if (prog) return prog;

    const d = [];
    if (vcol) d.push('USE_VCOLOR');
    if (fog) d.push('USE_FOG');
    if (tone) d.push('TONE_MAPPING');
    if (srgb) d.push('OUTPUT_SRGB');
    if (mat.map) d.push('USE_MAP');
    if (mat.alphaMap) d.push('USE_ALPHAMAP');
    if (lit && ctx.shadow) d.push('USE_SHADOWMAP');
    if (mat.side === DoubleSide) d.push('DOUBLE_SIDED');
    if (mat.side === BackSide) d.push('BACK_SIDED');
    if (mat.flatShading) d.push('FLAT_SHADED');
    if (mat.sizeAttenuation) d.push('SIZE_ATTENUATION');
    if (t === 'dashed') d.push('DASHED');
    if (t === 'shader') for (const [k, v] of Object.entries(mat.defines || {})) d.push(`${k} ${v}`);
    const defs = d.map((x) => `#define ${x}`).join('\n');
    let vs, fs;
    switch (t) {
      case 'standard': vs = STANDARD_VERT; fs = STANDARD_FRAG; break;
      case 'basic': vs = BASIC_VERT; fs = BASIC_FRAG; break;
      case 'points': vs = POINTS_VERT; fs = POINTS_FRAG; break;
      case 'line': case 'dashed': vs = LINE_VERT; fs = LINE_FRAG; break;
      default: vs = mat.vertexShader; fs = mat.fragmentShader;
    }
    const key = `${t}|${defs}|${t === 'shader' ? vs + '\u0000' + fs : ''}`;
    prog = this._programs.get(key);
    if (!prog) {
      prog = this._link(vertexPrelude(defs) + vs, fragmentPrelude(defs) + fs);
      const gl = this.gl;
      gl.useProgram(prog.program);
      this._s.program = prog;
      const set = (n, unit) => { const u = prog.uniforms.get(n); if (u) gl.uniform1i(u.loc, unit); };
      set('shadowMap', UNIT_SHADOW); set('map', UNIT_MAP); set('alphaMap', UNIT_ALPHA);
      this._programs.set(key, prog);
    }
    cache.map.set(bits, prog);
    return prog;
  }

  _useProgram(p) { if (this._s.program !== p) { this.gl.useProgram(p.program); this._s.program = p; } }

  // ---------------------------------------------------------------- render state
  _depthMask(v) { if (this._s.depthWrite !== v) { this.gl.depthMask(v); this._s.depthWrite = v; } }
  _depthTest(v) { if (this._s.depthTest !== v) { if (v) this.gl.enable(this.gl.DEPTH_TEST); else this.gl.disable(this.gl.DEPTH_TEST); this._s.depthTest = v; } }
  _cull(mode, flip) {
    const gl = this.gl, s = this._s;
    // mode: 0 none, 1 cull back faces, 2 cull front faces
    if (s.cull !== mode) {
      if (mode === 0) gl.disable(gl.CULL_FACE);
      else { if (s.cull <= 0) gl.enable(gl.CULL_FACE); gl.cullFace(mode === 1 ? gl.BACK : gl.FRONT); }
      s.cull = mode;
    }
    if (s.flip !== flip) { gl.frontFace(flip ? gl.CW : gl.CCW); s.flip = flip; }
  }
  _blend(mat) {
    const gl = this.gl;
    let mode = mat.blending;
    if (mode === NormalBlending && !mat.transparent) mode = NoBlending;
    if (this._s.blend === mode) return;
    if (mode === NoBlending) gl.disable(gl.BLEND);
    else {
      gl.enable(gl.BLEND);
      gl.blendEquation(gl.FUNC_ADD);
      if (mode === AdditiveBlending) gl.blendFunc(gl.SRC_ALPHA, gl.ONE);
      else gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    }
    this._s.blend = mode;
  }
  _polygonOffset(on, f, u) {
    const gl = this.gl, s = this._s;
    if (s.poly !== on) { if (on) gl.enable(gl.POLYGON_OFFSET_FILL); else gl.disable(gl.POLYGON_OFFSET_FILL); s.poly = on; }
    if (on && (s.polyF !== f || s.polyU !== u)) { gl.polygonOffset(f, u); s.polyF = f; s.polyU = u; }
  }

  // ---------------------------------------------------------------- lights
  _makeLightState() {
    return {
      numHemi: 0, hemiSky: new Float32Array(MAX_HEMI * 3), hemiGround: new Float32Array(MAX_HEMI * 3), hemiDir: new Float32Array(MAX_HEMI * 3),
      numDir: 0, dirColor: new Float32Array(MAX_DIR * 3), dirDir: new Float32Array(MAX_DIR * 3),
      numPoint: 0, pointColor: new Float32Array(MAX_POINT * 3), pointPos: new Float32Array(MAX_POINT * 3), pointDistDecay: new Float32Array(MAX_POINT * 2),
      numSpot: 0, spotColor: new Float32Array(MAX_SPOT * 3), spotPos: new Float32Array(MAX_SPOT * 3), spotDir: new Float32Array(MAX_SPOT * 3), spotParams: new Float32Array(MAX_SPOT * 4),
      shadow: null,
    };
  }

  _setupLights(list) {
    const L = this._lights;
    L.numHemi = L.numDir = L.numPoint = L.numSpot = 0;
    L.shadow = null;
    // the shadow-casting sun goes first so it lands in slot 0 (the only one sampling the map)
    list.sort((a, b) => (b.isDirectionalLight && b.castShadow ? 1 : 0) - (a.isDirectionalLight && a.castShadow ? 1 : 0));
    for (const l of list) {
      const i3 = (n) => n * 3;
      const r = l.color.r * l.intensity, g = l.color.g * l.intensity, b = l.color.b * l.intensity;
      if (l.isHemisphereLight) {
        if (L.numHemi >= MAX_HEMI) continue;
        const k = i3(L.numHemi++);
        L.hemiSky.set([r, g, b], k);
        L.hemiGround.set([l.groundColor.r * l.intensity, l.groundColor.g * l.intensity, l.groundColor.b * l.intensity], k);
        _v.setFromMatrixPosition(l.matrixWorld).normalize();
        L.hemiDir.set([_v.x, _v.y, _v.z], k);
      } else if (l.isDirectionalLight) {
        if (L.numDir >= MAX_DIR) continue;
        const k = i3(L.numDir);
        L.dirColor.set([r, g, b], k);
        l.target.updateWorldMatrix(true, false);
        _v.setFromMatrixPosition(l.matrixWorld).sub(_v2.setFromMatrixPosition(l.target.matrixWorld)).normalize();
        L.dirDir.set([_v.x, _v.y, _v.z], k);
        if (L.numDir === 0 && l.castShadow && this.shadowMap.enabled) L.shadow = l;
        L.numDir++;
      } else if (l.isSpotLight) {
        if (L.numSpot >= MAX_SPOT || l.intensity <= 0) continue;
        const k = L.numSpot;
        L.spotColor.set([r, g, b], k * 3);
        _v.setFromMatrixPosition(l.matrixWorld);
        L.spotPos.set([_v.x, _v.y, _v.z], k * 3);
        l.target.updateWorldMatrix(true, false);
        _v2.setFromMatrixPosition(l.target.matrixWorld).sub(_v).normalize();
        L.spotDir.set([_v2.x, _v2.y, _v2.z], k * 3);
        L.spotParams.set([l.distance, l.decay, Math.cos(l.angle), Math.cos(l.angle * (1 - l.penumbra))], k * 4);
        L.numSpot++;
      } else if (l.isPointLight) {
        if (L.numPoint >= MAX_POINT || l.intensity <= 0) continue;
        const k = L.numPoint;
        L.pointColor.set([r, g, b], k * 3);
        _v.setFromMatrixPosition(l.matrixWorld);
        L.pointPos.set([_v.x, _v.y, _v.z], k * 3);
        L.pointDistDecay.set([l.distance, l.decay], k * 2);
        L.numPoint++;
      }
    }
  }

  _uploadLights(p) {
    const gl = this.gl, L = this._lights, u = p.uniforms;
    const i1 = (n, v) => { const e = u.get(n); if (e) gl.uniform1i(e.loc, v); };
    const v3 = (n, a) => { const e = u.get(n); if (e) gl.uniform3fv(e.loc, a); };
    i1('numHemi', L.numHemi); v3('hemiSky', L.hemiSky); v3('hemiGround', L.hemiGround); v3('hemiDir', L.hemiDir);
    i1('numDir', L.numDir); v3('dirColor', L.dirColor); v3('dirDir', L.dirDir);
    i1('numPoint', L.numPoint); v3('pointColor', L.pointColor); v3('pointPos', L.pointPos);
    let e = u.get('pointDistDecay'); if (e) gl.uniform2fv(e.loc, L.pointDistDecay);
    i1('numSpot', L.numSpot); v3('spotColor', L.spotColor); v3('spotPos', L.spotPos); v3('spotDir', L.spotDir);
    e = u.get('spotParams'); if (e) gl.uniform4fv(e.loc, L.spotParams);
  }

  // ---------------------------------------------------------------- shadows
  _renderShadow(light) {
    const gl = this.gl, sh = light.shadow;
    const w = sh.mapSize.x, h = sh.mapSize.y;
    let s = this._shadowMaps.get(light);
    if (!s || s.w !== w || s.h !== h) {
      if (s) { gl.deleteTexture(s.tex); gl.deleteFramebuffer(s.fb); }
      const tex = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.texStorage2D(gl.TEXTURE_2D, 1, gl.DEPTH_COMPONENT24, w, h);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      // hardware depth comparison: texture() on a sampler2DShadow returns the lit fraction
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_COMPARE_FUNC, gl.LEQUAL);
      const fb = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, fb);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, tex, 0);
      gl.drawBuffers([gl.NONE]);
      gl.readBuffer(gl.NONE);
      s = { tex, fb, w, h, cam: new OrthographicCamera(), vp: new Matrix4(), frustum: new Frustum() };
      this._shadowMaps.set(light, s);
    }
    // light camera: at the light, looking at its target, with the user's ortho box
    const cam = s.cam, src = sh.camera;
    cam.left = src.left; cam.right = src.right; cam.top = src.top; cam.bottom = src.bottom; cam.near = src.near; cam.far = src.far; cam.zoom = 1;
    cam.updateProjectionMatrix();
    light.updateWorldMatrix(true, false);
    light.target.updateWorldMatrix(true, false);
    cam.position.setFromMatrixPosition(light.matrixWorld);
    _v.setFromMatrixPosition(light.target.matrixWorld);
    cam.lookAt(_v);
    cam.updateMatrixWorld();
    s.vp.multiplyMatrices(cam.projectionMatrix, cam.matrixWorldInverse);
    s.frustum.setFromProjectionMatrix(s.vp);
    sh.matrix.multiplyMatrices(SHADOW_BIAS, s.vp);

    if (!this._depthProgram) this._depthProgram = this._link(DEPTH_VERT, DEPTH_FRAG);
    const p = this._depthProgram;
    this._useProgram(p);
    gl.uniformMatrix4fv(p.uniforms.get('lightViewProjection').loc, false, s.vp.elements);
    const modelLoc = p.uniforms.get('modelMatrix').loc;
    this._bindFb(s.fb);
    gl.viewport(0, 0, w, h);
    this._depthMask(true);
    this._depthTest(true);
    gl.clear(gl.DEPTH_BUFFER_BIT);
    this._polygonOffset(false, 0, 0);
    for (const o of this._casters) {
      if (o.frustumCulled && !this._inFrustum(o, s.frustum)) continue;
      const m = o.material;
      // render back faces into the map: lit front faces then never shadow themselves
      this._cull(m.side === DoubleSide ? 0 : m.side === BackSide ? 1 : 2, o.matrixWorld.determinant() < 0);
      const g = this._geometry(o.geometry);
      gl.uniformMatrix4fv(modelLoc, false, o.matrixWorld.elements);
      this._draw(o, g);
    }
    s.lightRef = light;
    return s;
  }

  _inFrustum(o, frustum) {
    const geo = o.geometry;
    if (!geo.boundingSphere) geo.computeBoundingSphere();
    _sphere.copy(geo.boundingSphere).applyMatrix4(o.matrixWorld);
    return frustum.intersectsSphere(_sphere);
  }

  // ---------------------------------------------------------------- frame
  _collect(obj, camera) {
    if (!obj.visible) return;
    if (obj.isLight) this._lightList.push(obj);
    else if ((obj.isMesh || obj.isPoints || obj.isLine) && obj.material && obj.material.visible && obj.geometry?.attributes.position) {
      if (obj.castShadow && obj.isMesh) this._casters.push(obj);
      if (!obj.frustumCulled || this._inFrustum(obj, _frustum)) {
        _v.setFromMatrixPosition(obj.matrixWorld).applyMatrix4(_projView);
        (obj.material.transparent ? this._transparent : this._opaque).push({ obj, z: _v.z, order: obj.renderOrder, mat: obj.material });
      }
    }
    const c = obj.children;
    for (let i = 0; i < c.length; i++) this._collect(c[i], camera);
  }

  render(scene, camera) {
    const gl = this.gl;
    if (this._frameDone) {
      const r = this.info.render;
      r.calls = r.triangles = r.points = r.lines = 0;
      r.frame++;
      this._frameDone = false;
    }
    this._renderId++;
    scene.updateMatrixWorld();
    if (!camera.parent) camera.updateMatrixWorld();
    _projView.multiplyMatrices(camera.projectionMatrix, camera.matrixWorldInverse);
    _frustum.setFromProjectionMatrix(_projView);

    this._opaque.length = 0; this._transparent.length = 0; this._lightList.length = 0; this._casters.length = 0;
    this._collect(scene, camera);
    this._opaque.sort((a, b) => a.order - b.order || (this._progId(a) - this._progId(b)) || a.mat.id - b.mat.id || a.z - b.z);
    this._transparent.sort((a, b) => a.order - b.order || b.z - a.z);
    this._setupLights(this._lightList);

    // shadow pass renders into its own framebuffer first
    const L = this._lights;
    let shadow = null;
    if (L.shadow && this._casters.length) shadow = this._renderShadow(L.shadow);

    // destination: the current render target (its multisampled buffer if any) or the canvas
    const target = this._target;
    if (target) {
      const r = this._renderTarget(target);
      this._bindFb(r.msFb || r.fb);
      gl.viewport(0, 0, target.width, target.height);
      if (r.msFb) this._msaaDirty = r;
    } else {
      this._bindFb(null);
      gl.viewport(0, 0, this.domElement.width, this.domElement.height);
    }

    if (this.autoClear) this.clear(true, true);
    if (scene.background && scene.background.isColor) {
      const keep = this._clearColor.clone(), ka = this._clearAlpha;
      this.setClearColor(scene.background, 1); this.clear(true, false); this.setClearColor(keep, ka);
    }

    const ctx = {
      camera, fog: scene.fog || null, shadow,
      pointScale: (this._target ? this._target.height : this.domElement.height) / 2,
    };
    if (shadow) { gl.activeTexture(gl.TEXTURE0 + UNIT_SHADOW); gl.bindTexture(gl.TEXTURE_2D, shadow.tex); }
    for (const it of this._opaque) this._renderObject(it.obj, ctx);
    for (const it of this._transparent) this._renderObject(it.obj, ctx);
    if (shadow) { gl.activeTexture(gl.TEXTURE0 + UNIT_SHADOW); gl.bindTexture(gl.TEXTURE_2D, null); }

    if (this._target === null) this._frameDone = true;
  }

  _progId(it) {
    // cheap stable grouping key for opaque sorting (material type, then id)
    const t = it.mat.type;
    return t === 'standard' ? 1 : t === 'basic' ? 2 : t === 'shader' ? 3 : 4;
  }

  _renderObject(obj, ctx) {
    const gl = this.gl, mat = obj.material;
    const p = this._program(mat, obj, ctx);
    this._useProgram(p);
    const u = p.uniforms, cam = ctx.camera;

    // per-render uniforms (camera, fog, lights, shadow) once per program per render call
    if (p.renderId !== this._renderId) {
      p.renderId = this._renderId;
      let e;
      if ((e = u.get('projectionMatrix'))) gl.uniformMatrix4fv(e.loc, false, cam.projectionMatrix.elements);
      if ((e = u.get('viewMatrix'))) gl.uniformMatrix4fv(e.loc, false, cam.matrixWorldInverse.elements);
      if ((e = u.get('cameraPosition'))) { _v.setFromMatrixPosition(cam.matrixWorld); gl.uniform3f(e.loc, _v.x, _v.y, _v.z); }
      if ((e = u.get('toneMappingExposure'))) gl.uniform1f(e.loc, this.toneMappingExposure);
      if (ctx.fog) {
        if ((e = u.get('fogColor'))) gl.uniform3f(e.loc, ctx.fog.color.r, ctx.fog.color.g, ctx.fog.color.b);
        if ((e = u.get('fogNear'))) gl.uniform1f(e.loc, ctx.fog.near);
        if ((e = u.get('fogFar'))) gl.uniform1f(e.loc, ctx.fog.far);
      }
      if ((e = u.get('pointScale'))) gl.uniform1f(e.loc, ctx.pointScale);
      if (mat.type === 'standard') this._uploadLights(p);
      if (ctx.shadow) {
        const sh = ctx.shadow.lightRef.shadow;
        if ((e = u.get('shadowMatrix'))) gl.uniformMatrix4fv(e.loc, false, sh.matrix.elements);
        if ((e = u.get('shadowBias'))) gl.uniform1f(e.loc, sh.bias);
        if ((e = u.get('shadowNormalBias'))) gl.uniform1f(e.loc, sh.normalBias);
        if ((e = u.get('shadowMapSize'))) gl.uniform2f(e.loc, ctx.shadow.w, ctx.shadow.h);
      }
    }

    // per-object
    let e;
    if ((e = u.get('modelMatrix'))) gl.uniformMatrix4fv(e.loc, false, obj.matrixWorld.elements);
    if ((e = u.get('modelViewMatrix')) || u.get('normalMatrix')) {
      _mv.multiplyMatrices(cam.matrixWorldInverse, obj.matrixWorld);
      if (e) gl.uniformMatrix4fv(e.loc, false, _mv.elements);
      if ((e = u.get('normalMatrix'))) gl.uniformMatrix3fv(e.loc, false, _nm.getNormalMatrix(_mv).elements);
    }
    if ((e = u.get('normalWorldMatrix'))) gl.uniformMatrix3fv(e.loc, false, _nw.getNormalMatrix(obj.matrixWorld).elements);
    if ((e = u.get('receiveShadow'))) gl.uniform1f(e.loc, obj.receiveShadow ? 1 : 0);

    // per-material
    if (mat.type === 'shader') this._uploadCustom(p, mat);
    else {
      const c = mat.color;
      if ((e = u.get('diffuse'))) gl.uniform3f(e.loc, c.r, c.g, c.b);
      if ((e = u.get('opacity'))) gl.uniform1f(e.loc, mat.opacity);
      if (mat.type === 'standard') {
        const em = mat.emissive, k = mat.emissiveIntensity;
        if ((e = u.get('emissive'))) gl.uniform3f(e.loc, em.r * k, em.g * k, em.b * k);
        if ((e = u.get('roughness'))) gl.uniform1f(e.loc, mat.roughness);
        if ((e = u.get('metalness'))) gl.uniform1f(e.loc, mat.metalness);
      }
      if (mat.map) this._bindTexture(mat.map, UNIT_MAP);
      if (mat.alphaMap) this._bindTexture(mat.alphaMap, UNIT_ALPHA);
      if (mat.type === 'points' && (e = u.get('size'))) gl.uniform1f(e.loc, mat.size);
      if (mat.type === 'dashed') {
        if ((e = u.get('dashSize'))) gl.uniform1f(e.loc, mat.dashSize);
        if ((e = u.get('totalSize'))) gl.uniform1f(e.loc, mat.dashSize + mat.gapSize);
        if ((e = u.get('dashScale'))) gl.uniform1f(e.loc, mat.scale);
      }
    }

    // render state
    this._blend(mat);
    this._depthTest(mat.depthTest);
    this._depthMask(mat.depthWrite);
    this._polygonOffset(mat.polygonOffset, mat.polygonOffsetFactor, mat.polygonOffsetUnits);
    const flip = obj.matrixWorld.determinant() < 0;
    this._cull(obj.isMesh ? (mat.side === DoubleSide ? 0 : mat.side === BackSide ? 2 : 1) : 0, flip);

    const g = this._geometry(obj.geometry);
    this._draw(obj, g);
  }

  _uploadCustom(p, mat) {
    const gl = this.gl;
    let unit = UNIT_CUSTOM;
    for (const name in mat.uniforms) {
      const e = p.uniforms.get(name);
      if (!e) continue;
      const v = mat.uniforms[name].value;
      switch (e.type) {
        case gl.FLOAT: if (typeof v === 'number') gl.uniform1f(e.loc, v); else if (v) gl.uniform1fv(e.loc, v); break;
        case gl.FLOAT_VEC2: if (v.isVector2) gl.uniform2f(e.loc, v.x, v.y); else gl.uniform2fv(e.loc, v); break;
        case gl.FLOAT_VEC3:
          if (v.isColor) gl.uniform3f(e.loc, v.r, v.g, v.b);
          else if (v.isVector3) gl.uniform3f(e.loc, v.x, v.y, v.z);
          else gl.uniform3fv(e.loc, v);
          break;
        case gl.FLOAT_VEC4: if (v.isVector4 || v.w !== undefined) gl.uniform4f(e.loc, v.x, v.y, v.z, v.w); else gl.uniform4fv(e.loc, v); break;
        case gl.INT: case gl.BOOL: gl.uniform1i(e.loc, v ? (v === true ? 1 : v | 0) : 0); break;
        case gl.FLOAT_MAT3: gl.uniformMatrix3fv(e.loc, false, v.elements); break;
        case gl.FLOAT_MAT4: gl.uniformMatrix4fv(e.loc, false, v.elements); break;
        case gl.SAMPLER_2D:
          this._bindTexture(v, unit);
          gl.uniform1i(e.loc, unit);
          unit++;
          break;
      }
    }
  }

  _draw(obj, g) {
    const gl = this.gl, geo = obj.geometry;
    const mode = obj.isPoints ? gl.POINTS : obj.isLine ? gl.LINE_STRIP : gl.TRIANGLES;
    const total = geo.index ? geo.index.count : geo.attributes.position.count;
    const start = Math.max(0, geo.drawRange.start);
    const count = Math.min(total - start, geo.drawRange.count);
    if (count <= 0) return;
    if (g.index) gl.drawElements(mode, count, g.index.type, start * g.index.bytesPer);
    else gl.drawArrays(mode, start, count);
    const r = this.info.render;
    r.calls++;
    if (mode === gl.TRIANGLES) r.triangles += count / 3; else if (mode === gl.POINTS) r.points += count; else r.lines += count - 1;
  }
}

function glType(gl, arr) {
  if (arr instanceof Float32Array) return gl.FLOAT;
  if (arr instanceof Uint16Array) return gl.UNSIGNED_SHORT;
  if (arr instanceof Uint8Array) return gl.UNSIGNED_BYTE;
  if (arr instanceof Int16Array) return gl.SHORT;
  if (arr instanceof Int8Array) return gl.BYTE;
  if (arr instanceof Uint32Array) return gl.UNSIGNED_INT;
  return gl.FLOAT;
}
