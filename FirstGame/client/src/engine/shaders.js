// Hand-written GLSL ES 3.00 (WebGL2 / OpenGL ES 3.0) effect shaders, run through the BoomGL
// engine's ShaderMaterial. The engine prepends #version, precision, the matrix uniforms and
// toneMap() / outputColor(); vertex shaders declare their own attributes.
import * as GL from '../gl/index.js';

const NOISE = /* glsl */ `
float hash31(vec3 p){ p = fract(p*0.3183099+.1); p*=17.0; return fract(p.x*p.y*p.z*(p.x+p.y+p.z)); }
float vnoise(vec3 x){
  vec3 i = floor(x); vec3 f = fract(x); f = f*f*(3.0-2.0*f);
  return mix(mix(mix(hash31(i+vec3(0,0,0)),hash31(i+vec3(1,0,0)),f.x),
                 mix(hash31(i+vec3(0,1,0)),hash31(i+vec3(1,1,0)),f.x),f.y),
             mix(mix(hash31(i+vec3(0,0,1)),hash31(i+vec3(1,0,1)),f.x),
                 mix(hash31(i+vec3(0,1,1)),hash31(i+vec3(1,1,1)),f.x),f.y),f.z);
}
float fbm3(vec3 p){ float a=0.5, s=0.0; for(int i=0;i<4;i++){ s+=a*vnoise(p); p*=2.03; a*=0.5; } return s; }
`;

// ------------------------------------------------------------------ SKY
export function skyMaterial(theme) {
  return new GL.ShaderMaterial({
    side: GL.BackSide,
    depthWrite: false,
    fog: false,
    uniforms: {
      uTop: { value: new GL.Color(theme.skyTop) },
      uHorizon: { value: new GL.Color(theme.skyHorizon) },
      uSunDir: { value: new GL.Vector3(...theme.sunDir).normalize() },
      uSunColor: { value: new GL.Color(theme.sunColor) },
      uTime: { value: 0 },
      uNight: { value: theme.sky === 'night' ? 1 : 0 },
      uCloud: { value: theme.sky === 'overcast' ? 0.85 : theme.sky === 'indoor' ? 0 : 0.35 },
    },
    vertexShader: /* glsl */ `
      in vec3 position;
      out vec3 vDir;
      void main(){
        vDir = normalize(position);
        vec4 p = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
        gl_Position = p.xyww;
      }`,
    fragmentShader: /* glsl */ `
      uniform vec3 uTop, uHorizon, uSunColor, uSunDir;
      uniform float uTime, uNight, uCloud;
      in vec3 vDir;
      ${NOISE}
      void main(){
        vec3 d = normalize(vDir);
        float h = clamp(d.y, -0.2, 1.0);
        vec3 col = mix(uHorizon, uTop, pow(max(h, 0.0), 0.55));
        col = mix(col, uHorizon * 0.6, smoothstep(0.0, -0.2, h));
        float sd = max(dot(d, uSunDir), 0.0);
        // sun / moon disc + glow
        float disc = smoothstep(0.9985, 0.9993, sd);
        col += uSunColor * (disc * (uNight > 0.5 ? 1.2 : 3.0) + pow(sd, 64.0) * 0.6 + pow(sd, 6.0) * 0.18);
        // clouds: fbm on a dome projection
        if (uCloud > 0.0 && d.y > 0.0) {
          vec2 uv = d.xz / (d.y + 0.15) * 1.6;
          float c = fbm3(vec3(uv * 1.2 + vec2(uTime * 0.01, 0.0), uTime * 0.005));
          c = smoothstep(0.55 - uCloud * 0.35, 0.95, c) * smoothstep(0.0, 0.25, d.y);
          vec3 cloudCol = mix(uHorizon * 1.05, vec3(1.0), 0.5) * (0.75 + 0.35 * sd);
          if (uNight > 0.5) cloudCol = vec3(0.08, 0.1, 0.16);
          col = mix(col, cloudCol, c * 0.85);
        }
        // stars at night
        if (uNight > 0.5 && d.y > 0.0) {
          vec3 sp = floor(d * 380.0);
          float s = hash31(sp);
          col += vec3(step(0.9975, s)) * (0.5 + 0.5 * sin(uTime * 2.0 + s * 100.0)) * smoothstep(0.05, 0.3, d.y);
        }
        fragColor = vec4(col, 1.0);
        fragColor = outputColor(fragColor);
      }`,
  });
}

// ------------------------------------------------------------------ VOLUMETRIC SMOKE
// Ray-marches 3D fbm noise inside a sphere; density fades in/out with age.
export function smokeMaterial() {
  return new GL.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    side: GL.BackSide,
    uniforms: {
      uTime: { value: 0 },
      uCenter: { value: new GL.Vector3() },
      uRadius: { value: 4.5 },
      uFade: { value: 1 },
      uCam: { value: new GL.Vector3() },
      uTint: { value: new GL.Color(0xc9ccd4) },
    },
    vertexShader: /* glsl */ `
      in vec3 position;
      out vec3 vWorld;
      void main(){
        vec4 w = modelMatrix * vec4(position, 1.0);
        vWorld = w.xyz;
        gl_Position = projectionMatrix * viewMatrix * w;
      }`,
    fragmentShader: /* glsl */ `
      uniform float uTime, uRadius, uFade;
      uniform vec3 uCenter, uCam, uTint;
      in vec3 vWorld;
      ${NOISE}
      void main(){
        vec3 ro = uCam;
        vec3 rd = normalize(vWorld - uCam);
        vec3 oc = ro - uCenter;
        float b = dot(oc, rd);
        float c = dot(oc, oc) - uRadius * uRadius;
        float h = b * b - c;
        if (h < 0.0) discard;
        h = sqrt(h);
        float t0 = max(-b - h, 0.0);
        float t1 = -b + h;
        float stepLen = (t1 - t0) / 10.0;
        float dens = 0.0;
        for (int i = 0; i < 10; i++) {
          vec3 p = ro + rd * (t0 + stepLen * (float(i) + 0.5));
          vec3 q = (p - uCenter) / uRadius;
          float r = length(q);
          float n = fbm3(p * 0.55 + vec3(0.0, -uTime * 0.25, uTime * 0.1));
          float d = smoothstep(1.0, 0.35, r) * (0.55 + n * 0.9);
          dens += d * stepLen;
        }
        float a = 1.0 - exp(-dens * 1.35);
        a *= uFade;
        float light = 0.75 + 0.25 * smoothstep(-1.0, 1.0, rd.y);
        fragColor = vec4(uTint * light, clamp(a, 0.0, 0.985));
      }`,
  });
}

// ------------------------------------------------------------------ WATER
export function waterMaterial(theme) {
  return new GL.ShaderMaterial({
    transparent: true,
    uniforms: {
      uTime: { value: 0 },
      uSky: { value: new GL.Color(theme.skyHorizon) },
      uDeep: { value: new GL.Color(0x0b3a52) },
      uSunDir: { value: new GL.Vector3(...theme.sunDir).normalize() },
      uSunColor: { value: new GL.Color(theme.sunColor) },
      uCam: { value: new GL.Vector3() },
      fogColor: { value: new GL.Color(theme.fog) },
      fogNear: { value: theme.fogNear },
      fogFar: { value: theme.fogFar },
    },
    vertexShader: /* glsl */ `
      in vec3 position;
      uniform float uTime;
      out vec3 vWorld;
      void main(){
        vec4 w = modelMatrix * vec4(position, 1.0);
        w.y += sin(w.x * 0.6 + uTime * 1.3) * 0.06 + cos(w.z * 0.5 + uTime * 1.1) * 0.06;
        vWorld = w.xyz;
        gl_Position = projectionMatrix * viewMatrix * w;
      }`,
    fragmentShader: /* glsl */ `
      uniform float uTime, fogNear, fogFar;
      uniform vec3 uSky, uDeep, uSunDir, uSunColor, uCam, fogColor;
      in vec3 vWorld;
      ${NOISE}
      void main(){
        vec2 p = vWorld.xz;
        float e = 0.15;
        float h0 = fbm3(vec3(p * 0.35, uTime * 0.35));
        float hx = fbm3(vec3((p + vec2(e, 0.0)) * 0.35, uTime * 0.35));
        float hz = fbm3(vec3((p + vec2(0.0, e)) * 0.35, uTime * 0.35));
        vec3 n = normalize(vec3((h0 - hx) * 2.2, 1.0, (h0 - hz) * 2.2));
        vec3 v = normalize(uCam - vWorld);
        float fres = pow(1.0 - max(dot(n, v), 0.0), 4.0);
        vec3 r = reflect(-v, n);
        float spec = pow(max(dot(r, uSunDir), 0.0), 120.0);
        vec3 col = mix(uDeep, uSky, 0.2 + fres * 0.8) + uSunColor * spec * 2.0;
        col += vec3(0.9) * smoothstep(0.62, 0.7, h0) * 0.15; // foam streaks
        float dist = length(uCam - vWorld);
        float f = smoothstep(fogNear, fogFar, dist);
        fragColor = vec4(mix(col, fogColor, f), 0.9);
        fragColor = outputColor(fragColor);
      }`,
  });
}

// ------------------------------------------------------------------ BEAM (laser + tracers)
export function beamMaterial(color, core = 1.0) {
  return new GL.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    blending: GL.AdditiveBlending,
    uniforms: { uColor: { value: new GL.Color(color) }, uFade: { value: 1 }, uCore: { value: core }, uTime: { value: 0 } },
    vertexShader: /* glsl */ `
      in vec3 position; in vec2 uv;
      out vec2 vUv;
      void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
    fragmentShader: /* glsl */ `
      uniform vec3 uColor; uniform float uFade, uCore, uTime;
      in vec2 vUv;
      void main(){
        float d = abs(vUv.y - 0.5) * 2.0;
        float core = smoothstep(0.35, 0.0, d) * uCore;
        float glow = smoothstep(1.0, 0.0, d);
        float along = smoothstep(0.0, 0.08, vUv.x) * (0.55 + 0.45 * vUv.x);
        vec3 col = uColor * glow * 1.4 + vec3(1.0) * core;
        fragColor = vec4(col, (glow * 0.8 + core) * uFade * along);
      }`,
  });
}

// ------------------------------------------------------------------ CLOAK (shimmering refraction look)
export function cloakMaterial() {
  return new GL.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    uniforms: { uTime: { value: 0 }, uMove: { value: 0 }, uAlpha: { value: 1 } },
    vertexShader: /* glsl */ `
      in vec3 position; in vec3 normal;
      uniform float uTime;
      out vec3 vN; out vec3 vView; out vec3 vW;
      void main(){
        vec4 w = modelMatrix * vec4(position, 1.0);
        vW = w.xyz;
        vN = normalize(mat3(modelMatrix) * normal);
        vView = normalize(cameraPosition - w.xyz);
        gl_Position = projectionMatrix * viewMatrix * w;
      }`,
    fragmentShader: /* glsl */ `
      uniform float uTime, uMove, uAlpha;
      in vec3 vN; in vec3 vView; in vec3 vW;
      ${NOISE}
      void main(){
        float fres = pow(1.0 - abs(dot(normalize(vN), vView)), 3.0);
        float n = vnoise(vW * 6.0 + vec3(0.0, uTime * 3.0, 0.0));
        float bands = smoothstep(0.45, 0.55, fract(vW.y * 4.0 - uTime * 1.5 + n * 0.5));
        float a = (fres * 0.55 + bands * 0.05) * (0.25 + uMove * 0.75);
        vec3 col = mix(vec3(0.6, 0.7, 1.0), vec3(0.85, 0.6, 1.0), n);
        fragColor = vec4(col, a * uAlpha);
      }`,
  });
}

// ------------------------------------------------------------------ X-RAY (pulse reveal) outline
export function xrayMaterial(color) {
  return new GL.ShaderMaterial({
    transparent: true,
    depthTest: false,
    depthWrite: false,
    blending: GL.AdditiveBlending,
    uniforms: { uColor: { value: new GL.Color(color) }, uTime: { value: 0 }, uAlpha: { value: 1 } },
    vertexShader: /* glsl */ `
      in vec3 position; in vec3 normal;
      out vec3 vN; out vec3 vView;
      void main(){
        vec4 w = modelMatrix * vec4(position + normal * 0.03, 1.0);
        vN = normalize(mat3(modelMatrix) * normal);
        vView = normalize(cameraPosition - w.xyz);
        gl_Position = projectionMatrix * viewMatrix * w;
      }`,
    fragmentShader: /* glsl */ `
      uniform vec3 uColor; uniform float uTime, uAlpha;
      in vec3 vN; in vec3 vView;
      void main(){
        float fres = pow(1.0 - abs(dot(normalize(vN), vView)), 1.6);
        float pulse = 0.65 + 0.35 * sin(uTime * 9.0);
        fragColor = vec4(uColor * (0.4 + fres * 1.6), (0.25 + fres) * pulse * uAlpha);
      }`,
  });
}

// ------------------------------------------------------------------ ENERGY BARRIER
export function barrierMaterial(color) {
  return new GL.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    side: GL.DoubleSide,
    blending: GL.AdditiveBlending,
    uniforms: {
      uColor: { value: new GL.Color(color) }, uTime: { value: 0 }, uHp: { value: 1 }, uHit: { value: 0 },
      uHitPos: { value: new GL.Vector2(0.5, 0.5) }, uSpawn: { value: 0 },
    },
    vertexShader: /* glsl */ `
      in vec3 position; in vec2 uv;
      out vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
    fragmentShader: /* glsl */ `
      uniform vec3 uColor; uniform float uTime, uHp, uHit, uSpawn; uniform vec2 uHitPos;
      in vec2 vUv;
      // hexagon distance field
      float hexDist(vec2 p){ p = abs(p); return max(dot(p, normalize(vec2(1.0, 1.732))), p.x); }
      vec4 hexCoords(vec2 uv){
        vec2 r = vec2(1.0, 1.732); vec2 h = r * 0.5;
        vec2 a = mod(uv, r) - h; vec2 b = mod(uv - h, r) - h;
        vec2 gv = dot(a, a) < dot(b, b) ? a : b;
        return vec4(gv, uv - gv);
      }
      void main(){
        vec2 uv = vUv * vec2(6.0, 4.4);
        vec4 hc = hexCoords(uv);
        float edge = smoothstep(0.42, 0.5, hexDist(hc.xy));
        float flick = 0.5 + 0.5 * sin(uTime * 3.0 + hc.z * 1.7 + hc.w * 2.3);
        float border = smoothstep(0.06, 0.0, min(min(vUv.x, 1.0 - vUv.x), min(vUv.y, 1.0 - vUv.y)));
        float ripple = 0.0;
        if (uHit > 0.0) {
          float d = distance(vUv * vec2(1.4, 1.0), uHitPos * vec2(1.4, 1.0));
          ripple = smoothstep(0.08, 0.0, abs(d - (1.0 - uHit) * 0.8)) * uHit;
        }
        float rise = smoothstep(uSpawn - 0.1, uSpawn, 1.0 - vUv.y);
        float damage = mix(1.0, 0.4 + 0.6 * step(0.5, fract(uTime * 8.0)), step(uHp, 0.3));
        float a = (0.12 + edge * 0.5 * (0.6 + 0.4 * flick) + border * 0.8 + ripple * 1.5) * damage * rise;
        fragColor = vec4(uColor * (1.0 + ripple * 2.0), a);
      }`,
  });
}

// ------------------------------------------------------------------ TARGET (pop-in + dissolve)
export function targetMaterial() {
  return new GL.ShaderMaterial({
    transparent: true,
    side: GL.DoubleSide,
    uniforms: {
      uTime: { value: 0 }, uPop: { value: 0 }, uDissolve: { value: 0 }, uKind: { value: 0 }, uShape: { value: 0 },
      uFlash: { value: 0 },
    },
    vertexShader: /* glsl */ `
      in vec3 position; in vec2 uv;
      out vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
    fragmentShader: /* glsl */ `
      uniform float uTime, uPop, uDissolve, uKind, uShape, uFlash;
      in vec2 vUv;
      ${NOISE}
      void main(){
        vec2 p = vUv * 2.0 - 1.0;
        float shapeD = uShape < 0.5 ? length(p) : max(abs(p.x), abs(p.y) * 1.0);
        if (shapeD > 1.0) discard;
        float rings = step(0.5, fract(shapeD * 2.5));
        vec3 a = vec3(1.0, 0.25, 0.45), b = vec3(1.0);
        if (uKind > 1.5) { a = vec3(0.9, 0.05, 0.05); b = vec3(0.15, 0.0, 0.0); }
        else if (uKind > 0.5) { a = vec3(1.0, 0.78, 0.1); b = vec3(1.0, 0.95, 0.6); }
        vec3 col = mix(a, b, rings);
        if (shapeD < 0.18) col = vec3(1.0);
        float rim = smoothstep(0.85, 1.0, shapeD);
        col = mix(col, vec3(0.1, 0.9, 1.0), rim * 0.8);
        float n = vnoise(vec3(vUv * 14.0, uTime));
        if (n < uDissolve) discard;
        float burn = smoothstep(uDissolve + 0.1, uDissolve, n) * step(0.001, uDissolve);
        col += vec3(1.0, 0.6, 0.2) * burn * 3.0 + vec3(uFlash);
        col *= 0.9 + 0.3 * uPop;
        fragColor = vec4(col * 1.4, 1.0);
      }`,
  });
}

// ------------------------------------------------------------------ SPAWN-PROTECTION SHIMMER
export function shieldMaterial(color) {
  return new GL.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    blending: GL.AdditiveBlending,
    uniforms: { uColor: { value: new GL.Color(color) }, uTime: { value: 0 }, uAlpha: { value: 1 } },
    vertexShader: /* glsl */ `
      in vec3 position; in vec3 normal;
      out vec3 vN; out vec3 vView; out vec3 vP;
      void main(){
        vec4 w = modelMatrix * vec4(position, 1.0);
        vP = position;
        vN = normalize(mat3(modelMatrix) * normal);
        vView = normalize(cameraPosition - w.xyz);
        gl_Position = projectionMatrix * viewMatrix * w;
      }`,
    fragmentShader: /* glsl */ `
      uniform vec3 uColor; uniform float uTime, uAlpha;
      in vec3 vN; in vec3 vView; in vec3 vP;
      void main(){
        float fres = pow(1.0 - abs(dot(normalize(vN), vView)), 2.5);
        float scan = smoothstep(0.0, 0.05, abs(fract(vP.y * 3.0 - uTime * 1.5) - 0.5) - 0.42);
        fragColor = vec4(uColor, (fres * 0.7 + scan * 0.25) * uAlpha);
      }`,
  });
}

// ------------------------------------------------------------------ COIN / RELIC GLOW
export function coinMaterial() {
  return new GL.ShaderMaterial({
    uniforms: { uTime: { value: 0 } },
    vertexShader: /* glsl */ `
      in vec3 position; in vec3 normal; in vec2 uv;
      out vec3 vN; out vec3 vView; out vec2 vUv;
      void main(){
        vec4 w = modelMatrix * vec4(position, 1.0);
        vN = normalize(mat3(modelMatrix) * normal);
        vView = normalize(cameraPosition - w.xyz);
        vUv = uv;
        gl_Position = projectionMatrix * viewMatrix * w;
      }`,
    fragmentShader: /* glsl */ `
      uniform float uTime;
      in vec3 vN; in vec3 vView; in vec2 vUv;
      void main(){
        float ndv = max(dot(normalize(vN), vView), 0.0);
        float fres = pow(1.0 - ndv, 2.0);
        float sweep = smoothstep(0.08, 0.0, abs(fract(vUv.x + vUv.y - uTime * 0.6) - 0.5));
        vec3 gold = vec3(1.0, 0.72, 0.18);
        vec3 col = gold * (0.55 + 0.6 * ndv) + vec3(1.0, 0.9, 0.5) * (fres * 1.2 + sweep * 0.8);
        fragColor = vec4(col * 1.3, 1.0);
        fragColor = outputColor(fragColor);
      }`,
  });
}

// ------------------------------------------------------------------ LED WALL (Target Range backdrop)
export function ledMaterial() {
  return new GL.ShaderMaterial({
    uniforms: { uTime: { value: 0 }, uIntensity: { value: 1 } },
    side: GL.DoubleSide,
    vertexShader: /* glsl */ `
      in vec3 position; in vec2 uv;
out vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
    fragmentShader: /* glsl */ `
      uniform float uTime, uIntensity;
      in vec2 vUv;
      void main(){
        vec2 g = vUv * vec2(260.0, 90.0);
        vec2 f = fract(g) - 0.5;
        float dotMask = smoothstep(0.42, 0.25, length(f));
        vec2 c = floor(g) / vec2(260.0, 90.0);
        float wave = 0.5 + 0.5 * sin(c.x * 14.0 + uTime * 0.8) * sin(c.y * 9.0 - uTime * 0.6);
        vec3 col = mix(vec3(0.05, 0.02, 0.12), vec3(0.25, 0.05, 0.35), wave);
        float grid = step(0.985, fract(c.x * 12.0)) + step(0.97, fract(c.y * 6.0));
        col += vec3(0.0, 0.35, 0.45) * grid * 0.5;
        fragColor = vec4(col * dotMask * uIntensity + vec3(0.01), 1.0);
        fragColor = outputColor(fragColor);
      }`,
  });
}

// ------------------------------------------------------------------ SIGHT RETICLE (lens quad on optics)
export function reticleMaterial(kind) {
  return new GL.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    uniforms: { uKind: { value: kind === 'holo' ? 1 : kind === 'acog' ? 2 : 0 }, uColor: { value: new GL.Color(kind === 'acog' ? 0xff3b1f : 0xff2a4a) } },
    vertexShader: /* glsl */ `
      in vec3 position; in vec2 uv;
out vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
    fragmentShader: /* glsl */ `
      uniform float uKind; uniform vec3 uColor;
      in vec2 vUv;
      void main(){
        vec2 p = vUv * 2.0 - 1.0;
        float r = length(p);
        if (r > 1.0) discard;
        float a = 0.0;
        if (uKind < 0.5) a = smoothstep(0.09, 0.03, r);
        else if (uKind < 1.5) a = smoothstep(0.05, 0.0, abs(r - 0.55)) + smoothstep(0.06, 0.02, r);
        else { a = smoothstep(0.035, 0.0, abs(p.x)) * step(p.y, 0.0) * step(-0.6, p.y) + smoothstep(0.07, 0.02, length(p - vec2(0.0, 0.02))); }
        vec3 glass = vec3(0.4, 0.6, 0.7) * 0.06;
        fragColor = vec4(uColor * a * 2.0 + glass, max(a, 0.12));
      }`,
  });
}

// ------------------------------------------------------------------ POST-PROCESS (screen effects)
export function postMaterial() {
  return new GL.ShaderMaterial({
    depthTest: false,
    depthWrite: false,
    uniforms: {
      tDiffuse: { value: null },
      uRes: { value: new GL.Vector2(1, 1) },
      uTime: { value: 0 },
      uFlash: { value: 0 }, // stun white-out 0..1
      uDamage: { value: 0 }, // damage vignette pulse 0..1
      uLowHp: { value: 0 }, // desaturation 0..1
      uScope: { value: 0 }, // full scope overlay 0..1
      uAds: { value: 0 },
      uBlack: { value: 0 }, // fade to black (seeker cage / hunters during hide)
      uAberration: { value: 0 },
      uDamageDir: { value: new GL.Vector2(0, 0) },
      uTeamTint: { value: new GL.Color(0x000000) },
    },
    vertexShader: /* glsl */ `
      in vec3 position; in vec2 uv;
out vec2 vUv; void main(){ vUv = uv; gl_Position = vec4(position.xy, 0.0, 1.0); }`,
    fragmentShader: /* glsl */ `
      uniform sampler2D tDiffuse;
      uniform vec2 uRes, uDamageDir;
      uniform float uTime, uFlash, uDamage, uLowHp, uScope, uAds, uBlack, uAberration;
      uniform vec3 uTeamTint;
      in vec2 vUv;
      void main(){
        vec2 uv = vUv;
        vec2 c = uv - 0.5;
        float aspect = uRes.x / uRes.y;
        // scope lens barrel distortion
        if (uScope > 0.0) { uv = 0.5 + c * (1.0 - 0.08 * uScope * dot(c, c) * 4.0); }
        float ab = uAberration * 0.006 + uScope * 0.0015;
        vec3 col;
        col.r = texture(tDiffuse, uv + c * ab).r;
        col.g = texture(tDiffuse, uv).g;
        col.b = texture(tDiffuse, uv - c * ab).b;
        // low health: desaturate + red pulse
        float lum = dot(col, vec3(0.299, 0.587, 0.114));
        col = mix(col, vec3(lum) * vec3(1.05, 0.9, 0.9), uLowHp * 0.7);
        // damage vignette biased toward the hit direction
        vec2 cc = vec2(c.x * aspect, c.y);
        float vig = smoothstep(0.35, 0.95, length(cc));
        float dirBias = 1.0 + max(dot(normalize(cc + 1e-4), uDamageDir), 0.0) * 1.5;
        col = mix(col, vec3(0.65, 0.0, 0.02), clamp(vig * (uDamage * dirBias + uLowHp * (0.35 + 0.15 * sin(uTime * 6.0))), 0.0, 0.85));
        // ADS soft vignette
        col *= 1.0 - smoothstep(0.45, 1.1, length(cc)) * 0.35 * uAds;
        // full scope: black ring + crosshair + mil dots
        if (uScope > 0.0) {
          float r = length(cc);
          float ring = smoothstep(0.43, 0.445, r);
          float lens = smoothstep(0.445, 0.38, r);
          float hair = (step(abs(cc.x), 0.0012) + step(abs(cc.y), 0.0012)) * step(0.03, r) * (1.0 - step(0.43, r));
          float thick = (step(abs(cc.x), 0.004) * step(0.2, abs(cc.y)) + step(abs(cc.y), 0.004) * step(0.2, abs(cc.x)));
          float dotC = step(r, 0.003);
          vec3 sc = col * (0.85 + 0.15 * lens);
          sc = mix(sc, vec3(0.0), clamp(hair + thick + dotC, 0.0, 1.0));
          sc += vec3(0.2, 0.25, 0.3) * smoothstep(0.38, 0.44, r) * 0.25; // lens edge glare
          col = mix(col, mix(sc, vec3(0.0), ring), uScope);
        }
        col = mix(col, vec3(8.0), clamp(uFlash, 0.0, 1.0));
        col = mix(col, vec3(0.0), uBlack);
        fragColor = vec4(col, 1.0);
        fragColor.rgb = toneMap(fragColor.rgb);
        fragColor = outputColor(fragColor);
      }`,
  });
}

// ------------------------------------------------------------------ simple additive glow sprite
export function glowMaterial(color) {
  return new GL.ShaderMaterial({
    transparent: true,
    depthWrite: false,
    blending: GL.AdditiveBlending,
    uniforms: { uColor: { value: new GL.Color(color) }, uAlpha: { value: 1 } },
    vertexShader: /* glsl */ `
      in vec3 position; in vec2 uv;
out vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`,
    fragmentShader: /* glsl */ `
      uniform vec3 uColor; uniform float uAlpha; in vec2 vUv;
      void main(){ float d = length(vUv - 0.5) * 2.0; float a = smoothstep(1.0, 0.0, d); fragColor = vec4(uColor * (1.0 + smoothstep(0.4, 0.0, d)), a * a * uAlpha); }`,
  });
}
