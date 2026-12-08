// BoomGL engine — GLSL ES 3.00 sources for the built-in materials, plus the prelude every
// program gets (engine uniforms, output colour transform). Lighting is done in world space
// with a metal/roughness BRDF: Lambert diffuse + GGX specular (Smith-correlated visibility,
// Schlick Fresnel), hemisphere ambient, directional/point/spot lights and a PCF shadow map.

export const MAX_DIR = 3, MAX_POINT = 24, MAX_SPOT = 4, MAX_HEMI = 2;

/** Attribute slots are fixed for every program so one VAO per geometry works with all of them. */
export const ATTRIB = { position: 0, normal: 1, uv: 2, color: 3, lineDistance: 4 };

export function vertexPrelude(defines) {
  return `#version 300 es
${defines}
precision highp float;
precision highp int;
uniform mat4 modelMatrix;
uniform mat4 modelViewMatrix;
uniform mat4 projectionMatrix;
uniform mat4 viewMatrix;
uniform mat3 normalMatrix;
uniform vec3 cameraPosition;
`;
}

export function fragmentPrelude(defines) {
  return `#version 300 es
${defines}
precision highp float;
precision highp int;
precision highp sampler2DShadow;
uniform mat4 viewMatrix;
uniform vec3 cameraPosition;
uniform float toneMappingExposure;
layout(location = 0) out highp vec4 fragColor;

// ACES filmic curve (Narkowicz / Hill fit of the RRT+ODT), applied in linear light
vec3 RRTAndODTFit(vec3 v) {
  vec3 a = v * (v + 0.0245786) - 0.000090537;
  vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
  return a / b;
}
vec3 acesFilmic(vec3 color) {
  const mat3 ACESInputMat = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777);
  const mat3 ACESOutputMat = mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602);
  color *= toneMappingExposure / 0.6;
  color = ACESInputMat * color;
  color = RRTAndODTFit(color);
  color = ACESOutputMat * color;
  return clamp(color, 0.0, 1.0);
}
vec3 toneMap(vec3 c) {
#ifdef TONE_MAPPING
  return acesFilmic(c);
#else
  return c;
#endif
}
vec4 linearToSRGB(vec4 v) {
  return vec4(mix(pow(v.rgb, vec3(0.41666)) * 1.055 - vec3(0.055), v.rgb * 12.92, vec3(lessThanEqual(v.rgb, vec3(0.0031308)))), v.a);
}
// Final colour transform: when drawing straight to the canvas encode to sRGB; offscreen
// buffers stay linear (the post pass encodes once at the end).
vec4 outputColor(vec4 c) {
#ifdef OUTPUT_SRGB
  return linearToSRGB(c);
#else
  return c;
#endif
}
`;
}

// ------------------------------------------------------------------ lit (metal / roughness)
export const STANDARD_VERT = `
in vec3 position;
in vec3 normal;
in vec2 uv;
in vec3 color;
uniform mat3 normalWorldMatrix;
out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUv;
out vec3 vColor;
out float vFogDepth;
#ifdef USE_SHADOWMAP
uniform mat4 shadowMatrix;
uniform float shadowNormalBias;
out vec4 vShadowCoord;
#endif
void main() {
  vec4 world = modelMatrix * vec4(position, 1.0);
  vWorldPos = world.xyz;
  vNormal = normalize(normalWorldMatrix * normal);
  vUv = uv;
#ifdef USE_VCOLOR
  vColor = color;
#else
  vColor = vec3(1.0);
#endif
#ifdef USE_SHADOWMAP
  // push the lookup point off the surface along its normal to kill self-shadowing acne
  vShadowCoord = shadowMatrix * vec4(world.xyz + vNormal * shadowNormalBias, 1.0);
#endif
  vec4 mv = viewMatrix * world;
  vFogDepth = -mv.z;
  gl_Position = projectionMatrix * mv;
}`;

export const STANDARD_FRAG = `
#define PI 3.141592653589793
#define RECIPROCAL_PI 0.3183098861837907
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUv;
in vec3 vColor;
in float vFogDepth;

uniform vec3 diffuse;
uniform float opacity;
uniform vec3 emissive;
uniform float roughness;
uniform float metalness;
#ifdef USE_MAP
uniform sampler2D map;
#endif
#ifdef USE_ALPHAMAP
uniform sampler2D alphaMap;
#endif

uniform int numHemi;
uniform vec3 hemiSky[${MAX_HEMI}];
uniform vec3 hemiGround[${MAX_HEMI}];
uniform vec3 hemiDir[${MAX_HEMI}];
uniform int numDir;
uniform vec3 dirColor[${MAX_DIR}];
uniform vec3 dirDir[${MAX_DIR}];   // surface -> light
uniform int numPoint;
uniform vec3 pointColor[${MAX_POINT}];
uniform vec3 pointPos[${MAX_POINT}];
uniform vec2 pointDistDecay[${MAX_POINT}];
uniform int numSpot;
uniform vec3 spotColor[${MAX_SPOT}];
uniform vec3 spotPos[${MAX_SPOT}];
uniform vec3 spotDir[${MAX_SPOT}];   // light -> where it points
uniform vec4 spotParams[${MAX_SPOT}]; // distance, decay, cos(cone), cos(penumbra edge)

#ifdef USE_FOG
uniform vec3 fogColor;
uniform float fogNear;
uniform float fogFar;
#endif

#ifdef USE_SHADOWMAP
uniform sampler2DShadow shadowMap;
uniform vec2 shadowMapSize;
uniform float shadowBias;
uniform float receiveShadow;
in vec4 vShadowCoord;
// 3x3 percentage-closer filter; each tap is itself a bilinear hardware comparison
float shadowFactor() {
  vec3 c = vShadowCoord.xyz / vShadowCoord.w;
  c.z += shadowBias;
  if (c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0 || c.z > 1.0) return 1.0;
  vec2 t = 1.0 / shadowMapSize;
  float s = 0.0;
  for (int y = -1; y <= 1; y++)
    for (int x = -1; x <= 1; x++)
      s += texture(shadowMap, vec3(c.xy + vec2(float(x), float(y)) * t, c.z));
  return s / 9.0;
}
#endif

float pow2(float x) { return x * x; }
float pow4(float x) { float x2 = x * x; return x2 * x2; }

vec3 fresnelSchlick(vec3 f0, float dotVH) {
  float f = exp2((-5.55473 * dotVH - 6.98316) * dotVH); // fast pow(1 - dotVH, 5)
  return f0 * (1.0 - f) + f;
}
float visibilitySmithGGX(float alpha, float dotNL, float dotNV) {
  float a2 = pow2(alpha);
  float gv = dotNL * sqrt(a2 + (1.0 - a2) * pow2(dotNV));
  float gl = dotNV * sqrt(a2 + (1.0 - a2) * pow2(dotNL));
  return 0.5 / max(gv + gl, 1e-6);
}
float distributionGGX(float alpha, float dotNH) {
  float a2 = pow2(alpha);
  float d = pow2(dotNH) * (a2 - 1.0) + 1.0;
  return RECIPROCAL_PI * a2 / pow2(d);
}
vec3 specularGGX(vec3 L, vec3 V, vec3 N, vec3 f0, float rough) {
  float alpha = pow2(rough);
  vec3 H = normalize(L + V);
  float dotNL = clamp(dot(N, L), 0.0, 1.0);
  float dotNV = clamp(dot(N, V), 0.0, 1.0);
  float dotNH = clamp(dot(N, H), 0.0, 1.0);
  float dotVH = clamp(dot(V, H), 0.0, 1.0);
  return fresnelSchlick(f0, dotVH) * (visibilitySmithGGX(alpha, dotNL, dotNV) * distributionGGX(alpha, dotNH));
}
// inverse-power falloff with a smooth window so the light reaches exactly zero at 'cutoff'
float distanceAttenuation(float d, float cutoff, float decay) {
  float f = 1.0 / max(pow(d, decay), 0.01);
  if (cutoff > 0.0) f *= pow2(clamp(1.0 - pow4(d / cutoff), 0.0, 1.0));
  return f;
}

void main() {
  vec4 albedo = vec4(diffuse * vColor, opacity);
#ifdef USE_MAP
  albedo *= texture(map, vUv);
#endif
#ifdef USE_ALPHAMAP
  albedo.a *= texture(alphaMap, vUv).g;
#endif

#ifdef FLAT_SHADED
  vec3 N = normalize(cross(dFdx(vWorldPos), dFdy(vWorldPos)));
#else
  vec3 N = normalize(vNormal);
  #ifdef DOUBLE_SIDED
  N *= gl_FrontFacing ? 1.0 : -1.0;
  #endif
  #ifdef BACK_SIDED
  N = -N;
  #endif
#endif
  vec3 V = normalize(cameraPosition - vWorldPos);

  vec3 diffuseColor = albedo.rgb * (1.0 - metalness);
  vec3 f0 = mix(vec3(0.04), albedo.rgb, metalness);
  // widen the highlight where the normal changes quickly across the pixel (less sparkle)
  vec3 dxy = max(abs(dFdx(N)), abs(dFdy(N)));
  float rough = min(max(roughness, 0.0525) + max(max(dxy.x, dxy.y), dxy.z), 1.0);

  vec3 direct = vec3(0.0), spec = vec3(0.0), indirect = vec3(0.0);

  for (int i = 0; i < ${MAX_HEMI}; i++) {
    if (i >= numHemi) break;
    float w = 0.5 * dot(N, hemiDir[i]) + 0.5;
    indirect += mix(hemiGround[i], hemiSky[i], w);
  }
  for (int i = 0; i < ${MAX_DIR}; i++) {
    if (i >= numDir) break;
    vec3 L = dirDir[i];
    vec3 radiance = dirColor[i];
#ifdef USE_SHADOWMAP
    if (i == 0 && receiveShadow > 0.5) radiance *= shadowFactor();
#endif
    vec3 irr = clamp(dot(N, L), 0.0, 1.0) * radiance;
    direct += irr;
    spec += irr * specularGGX(L, V, N, f0, rough);
  }
  for (int i = 0; i < ${MAX_POINT}; i++) {
    if (i >= numPoint) break;
    vec3 d = pointPos[i] - vWorldPos;
    float dist = length(d);
    vec3 L = d / max(dist, 1e-4);
    vec3 irr = clamp(dot(N, L), 0.0, 1.0) * pointColor[i] * distanceAttenuation(dist, pointDistDecay[i].x, pointDistDecay[i].y);
    direct += irr;
    spec += irr * specularGGX(L, V, N, f0, rough);
  }
  for (int i = 0; i < ${MAX_SPOT}; i++) {
    if (i >= numSpot) break;
    vec3 d = spotPos[i] - vWorldPos;
    float dist = length(d);
    vec3 L = d / max(dist, 1e-4);
    float cone = smoothstep(spotParams[i].z, spotParams[i].w, dot(-L, spotDir[i]));
    vec3 irr = clamp(dot(N, L), 0.0, 1.0) * spotColor[i] * cone * distanceAttenuation(dist, spotParams[i].x, spotParams[i].y);
    direct += irr;
    spec += irr * specularGGX(L, V, N, f0, rough);
  }

  vec3 color = (direct + indirect) * diffuseColor * RECIPROCAL_PI + spec + emissive;
  vec4 outc = vec4(color, albedo.a);
#ifdef USE_FOG
  outc.rgb = mix(outc.rgb, fogColor, smoothstep(fogNear, fogFar, vFogDepth));
#endif
  outc.rgb = toneMap(outc.rgb);
  fragColor = outputColor(outc);
}`;

// ------------------------------------------------------------------ unlit
export const BASIC_VERT = `
in vec3 position;
in vec2 uv;
in vec3 color;
out vec2 vUv;
out vec3 vColor;
out float vFogDepth;
void main() {
  vUv = uv;
#ifdef USE_VCOLOR
  vColor = color;
#else
  vColor = vec3(1.0);
#endif
  vec4 mv = modelViewMatrix * vec4(position, 1.0);
  vFogDepth = -mv.z;
  gl_Position = projectionMatrix * mv;
}`;

export const BASIC_FRAG = `
in vec2 vUv;
in vec3 vColor;
in float vFogDepth;
uniform vec3 diffuse;
uniform float opacity;
#ifdef USE_MAP
uniform sampler2D map;
#endif
#ifdef USE_ALPHAMAP
uniform sampler2D alphaMap;
#endif
#ifdef USE_FOG
uniform vec3 fogColor;
uniform float fogNear;
uniform float fogFar;
#endif
void main() {
  vec4 c = vec4(diffuse * vColor, opacity);
#ifdef USE_MAP
  c *= texture(map, vUv);
#endif
#ifdef USE_ALPHAMAP
  c.a *= texture(alphaMap, vUv).g;
#endif
#ifdef USE_FOG
  c.rgb = mix(c.rgb, fogColor, smoothstep(fogNear, fogFar, vFogDepth));
#endif
  c.rgb = toneMap(c.rgb);
  fragColor = outputColor(c);
}`;

// ------------------------------------------------------------------ points (snow, sparks)
export const POINTS_VERT = `
in vec3 position;
in vec3 color;
uniform float size;
uniform float pointScale; // half the viewport height, for perspective size attenuation
out vec3 vColor;
out float vFogDepth;
void main() {
#ifdef USE_VCOLOR
  vColor = color;
#else
  vColor = vec3(1.0);
#endif
  vec4 mv = modelViewMatrix * vec4(position, 1.0);
  vFogDepth = -mv.z;
  gl_Position = projectionMatrix * mv;
#ifdef SIZE_ATTENUATION
  gl_PointSize = size * (pointScale / -mv.z);
#else
  gl_PointSize = size;
#endif
}`;

export const POINTS_FRAG = `
in vec3 vColor;
in float vFogDepth;
uniform vec3 diffuse;
uniform float opacity;
#ifdef USE_FOG
uniform vec3 fogColor;
uniform float fogNear;
uniform float fogFar;
#endif
void main() {
  vec4 c = vec4(diffuse * vColor, opacity);
#ifdef USE_FOG
  c.rgb = mix(c.rgb, fogColor, smoothstep(fogNear, fogFar, vFogDepth));
#endif
  c.rgb = toneMap(c.rgb);
  fragColor = outputColor(c);
}`;

// ------------------------------------------------------------------ lines (solid / dashed)
export const LINE_VERT = `
in vec3 position;
in vec3 color;
in float lineDistance;
uniform float dashScale;
out vec3 vColor;
out float vLineDistance;
out float vFogDepth;
void main() {
#ifdef USE_VCOLOR
  vColor = color;
#else
  vColor = vec3(1.0);
#endif
  vLineDistance = dashScale * lineDistance;
  vec4 mv = modelViewMatrix * vec4(position, 1.0);
  vFogDepth = -mv.z;
  gl_Position = projectionMatrix * mv;
}`;

export const LINE_FRAG = `
in vec3 vColor;
in float vLineDistance;
in float vFogDepth;
uniform vec3 diffuse;
uniform float opacity;
uniform float dashSize;
uniform float totalSize;
#ifdef USE_FOG
uniform vec3 fogColor;
uniform float fogNear;
uniform float fogFar;
#endif
void main() {
#ifdef DASHED
  if (mod(vLineDistance, totalSize) > dashSize) discard;
#endif
  vec4 c = vec4(diffuse * vColor, opacity);
#ifdef USE_FOG
  c.rgb = mix(c.rgb, fogColor, smoothstep(fogNear, fogFar, vFogDepth));
#endif
  c.rgb = toneMap(c.rgb);
  fragColor = outputColor(c);
}`;

// ------------------------------------------------------------------ shadow-map depth pass
export const DEPTH_VERT = `#version 300 es
precision highp float;
in vec3 position;
uniform mat4 modelMatrix;
uniform mat4 lightViewProjection;
void main() { gl_Position = lightViewProjection * modelMatrix * vec4(position, 1.0); }`;

export const DEPTH_FRAG = `#version 300 es
precision highp float;
void main() {}`;
