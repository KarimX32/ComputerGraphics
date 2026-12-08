// WebGL2 renderer: world pass + first-person viewmodel pass into a multisampled render
// target, then a fullscreen GLSL post pass for screen effects.
import * as GL from '../gl/index.js';
import { postMaterial } from './shaders.js';
import { setAnisotropy } from './textures.js';

export class Renderer {
  constructor(canvas, settings) {
    this.canvas = canvas;
    this.settings = settings;
    this.renderer = new GL.WebGLRenderer({ canvas, antialias: false, powerPreference: 'high-performance', stencil: false });
    const gl = this.renderer.getContext();
    if (!(gl instanceof WebGL2RenderingContext)) throw new Error('WebGL2 (OpenGL ES 3.0) is required');
    this.renderer.outputColorSpace = GL.SRGBColorSpace;
    this.renderer.toneMapping = GL.ACESFilmicToneMapping;
    this.renderer.toneMappingExposure = 1.0;
    this.renderer.shadowMap.type = GL.PCFShadowMap;
    setAnisotropy(Math.min(8, this.renderer.capabilities.getMaxAnisotropy()));

    this.scene = new GL.Scene();
    this.camera = new GL.PerspectiveCamera(settings.fov, 1, 0.05, 400);
    this.camera.rotation.order = 'YXZ';

    // viewmodel (gun + arms) rendered on top with its own FOV
    this.vmScene = new GL.Scene();
    this.vmCamera = new GL.PerspectiveCamera(74, 1, 0.01, 10);
    const vmLight = new GL.HemisphereLight(0xffffff, 0x444455, 1.6);
    const vmDir = new GL.DirectionalLight(0xffffff, 1.4);
    vmDir.position.set(0.6, 1, 0.8);
    this.vmScene.add(vmLight, vmDir);
    this.vmLight = vmLight;
    this.vmDir = vmDir;

    this.post = postMaterial();
    this.postScene = new GL.Scene();
    this.postCam = new GL.OrthographicCamera(-1, 1, 1, -1, 0, 1);
    this.postQuad = new GL.Mesh(new GL.PlaneGeometry(2, 2), this.post);
    this.postQuad.frustumCulled = false;
    this.postScene.add(this.postQuad);

    this.target = null;
    this.applyQuality();
    this.resize();
    window.addEventListener('resize', () => this.resize());
  }

  applyQuality() {
    const q = this.settings.quality;
    // device pixel ratio cap per preset; a 4K/retina screen at full density is far too many pixels
    this.maxDpr = q === 'low' ? 0.75 : q === 'medium' ? 1 : 1.5;
    this.renderer.shadowMap.enabled = q !== 'low';
    this.samples = q === 'low' ? 0 : q === 'medium' ? 2 : 4;
    this.dyn = 1; // dynamic resolution (lowered automatically when the frame rate drops)
    this.perf = { t: 0, n: 0, bad: 0, good: 0 };
    this.makeTarget();
    this.resize();
  }

  makeTarget() {
    if (this.target) this.target.dispose();
    this.target = new GL.WebGLRenderTarget(4, 4, {
      samples: this.samples,
      type: GL.HalfFloatType,
      colorSpace: GL.LinearSRGBColorSpace,
    });
  }

  resize() {
    const w = window.innerWidth, h = window.innerHeight;
    const dpr = Math.min(window.devicePixelRatio || 1, this.maxDpr || 1) * (this.dyn || 1);
    this.renderer.setPixelRatio(dpr);
    this.renderer.setSize(w, h, false);
    this.camera.aspect = w / h;
    this.camera.updateProjectionMatrix();
    this.vmCamera.aspect = w / h;
    this.vmCamera.updateProjectionMatrix();
    if (this.target) this.target.setSize(Math.floor(w * dpr), Math.floor(h * dpr));
    this.post.uniforms.uRes.value.set(w * dpr, h * dpr);
  }

  /** Dynamic resolution: drop render scale while under ~50 fps, creep back up when smooth again. */
  adapt(dt) {
    const p = this.perf;
    if (!p || dt <= 0 || dt > 0.25) return;
    p.t += dt; p.n++;
    if (p.t < 1) return;
    const avg = p.t / p.n;
    p.t = 0; p.n = 0;
    if (avg > 1 / 50) { p.bad++; p.good = 0; } else if (avg < 1 / 57) { p.good++; p.bad = 0; } else { p.bad = 0; p.good = 0; }
    if (p.bad >= 2 && this.dyn > 0.55) { this.dyn = Math.max(0.55, this.dyn - 0.12); p.bad = 0; this.resize(); }
    else if (p.good >= 4 && this.dyn < 1) { this.dyn = Math.min(1, this.dyn + 0.06); p.good = 0; this.resize(); }
  }

  render(time, drawViewmodel = true) {
    const r = this.renderer;
    this.post.uniforms.uTime.value = time;
    r.setRenderTarget(this.target);
    r.autoClear = true;
    r.render(this.scene, this.camera);
    if (drawViewmodel) {
      r.autoClear = false;
      r.clearDepth();
      r.render(this.vmScene, this.vmCamera);
      r.autoClear = true;
    }
    r.setRenderTarget(null);
    this.post.uniforms.tDiffuse.value = this.target.texture;
    r.render(this.postScene, this.postCam);
  }

  /** Simple render without post (menus / previews). */
  renderPlain(scene, camera) {
    this.renderer.setRenderTarget(null);
    this.renderer.render(scene, camera);
  }

  clearScene() {
    for (const c of [...this.scene.children]) {
      this.scene.remove(c);
      disposeTree(c);
    }
    this.scene.fog = null;
    this.scene.background = null;
  }

  info() { return this.renderer.info; }
}

export function disposeTree(obj) {
  obj.traverse((o) => {
    if (o.geometry && !o.geometry.userData?.shared) o.geometry.dispose();
    if (o.material && o.material.userData?.owned) {
      const mats = Array.isArray(o.material) ? o.material : [o.material];
      for (const m of mats) m.dispose();
    }
  });
}
