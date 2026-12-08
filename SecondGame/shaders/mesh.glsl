// Generic object shader. Variants via #defines:
//   WORLD      per-vertex material layer + tint (merged static meshes: buildings, docks, props)
//   INSTANCED  per-instance mat4 at locations 8..11, extra vec4 at 12 (tint rgb, wind phase)
//   SKINNED    GPU skinning: joints at 4, weights at 5, bone matrices in uBones[]
//   WIND       vertex sway for foliage (strength by height above the object's origin)
//   ALPHA      alpha-tested foliage cards (albedo texture alpha)
//   SHADOW     depth-only
#include "common.glsl"

#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aTan;  // tangent (or WORLD: rgb tint + layer)
#ifdef SKINNED
layout(location = 4) in uvec4 aJoints;
layout(location = 5) in vec4 aWeights;
uniform mat4 uBones[96];
#endif
#ifdef INSTANCED
layout(location = 8) in vec4 iM0;
layout(location = 9) in vec4 iM1;
layout(location = 10) in vec4 iM2;
layout(location = 11) in vec4 iM3;
layout(location = 12) in vec4 iExtra;
#endif
uniform mat4 uModel;
uniform mat4 uLightVP;
uniform float uWindAmount;
out vec3 vWorld;
out vec3 vNrm;
out vec2 vUV;
out vec4 vTan;
out vec4 vExtra;

uniform vec4 uImp;        // IMPOSTOR: frames, width, height, base y (model space)
uniform vec2 uImpCenter;  // IMPOSTOR: model-space xz centre

void main() {
#ifdef IMPOSTOR
    {
        mat4 Mi = mat4(iM0, iM1, iM2, iM3);
        vExtra = iExtra;
        float sc = length(Mi[0].xyz);
        float yaw = atan(-Mi[0].z, Mi[0].x);
        vec3 base = (Mi * vec4(uImpCenter.x, 0.0, uImpCenter.y, 1.0)).xyz;
#ifdef SHADOW
        vec3 toV = uSunDir.xyz;
#else
        vec3 toV = uCamPos.xyz - base;
#endif
        toV.y = 0.0;
        toV = dot(toV, toV) < 1e-8 ? vec3(0, 0, 1) : normalize(toV);
        float c = cos(yaw), s = sin(yaw);
        vec2 md = vec2(c * toV.x - s * toV.z, s * toV.x + c * toV.z);  // view dir in model space
        float N = uImp.x;
        float fi = mod(floor(atan(md.x, md.y) / 6.2831853 * N + 0.5) + N, N);
        vec3 right = vec3(toV.z, 0.0, -toV.x);
        vec3 wp = base + right * (aPos.x * uImp.y * sc) + vec3(0.0, (uImp.w + aPos.y * uImp.z) * sc, 0.0);
        // gentle canopy sway
        float t = uCamPos.w, ph = iExtra.w * 6.2831;
        wp.x += uMisc.z * aPos.y * aPos.y * 0.25 * sc * sin(t * 1.3 + ph);
        vWorld = wp;
        vNrm = toV;
        vTan = vec4(c, s, 0.0, 1.0);
        vUV = vec2((fi + aPos.x + 0.5) / N, aPos.y);
#ifdef SHADOW
        gl_Position = uLightVP * vec4(wp, 1.0);
#else
        gl_Position = uViewProj * vec4(wp, 1.0);
#endif
        return;
    }
#endif
    vec3 pos = aPos;
    vec3 nrm = aNrm;
    vec3 tan = aTan.xyz;
#ifdef SKINNED
    mat4 skin = uBones[aJoints.x] * aWeights.x + uBones[aJoints.y] * aWeights.y + uBones[aJoints.z] * aWeights.z +
                uBones[aJoints.w] * aWeights.w;
    pos = (skin * vec4(pos, 1)).xyz;
    nrm = mat3(skin) * nrm;
    tan = mat3(skin) * tan;
#endif
    mat4 M = uModel;
    vExtra = vec4(1, 1, 1, 0);
#ifdef INSTANCED
    M = mat4(iM0, iM1, iM2, iM3);
    vExtra = iExtra;
#endif
    vec4 wp = M * vec4(pos, 1);
#ifdef WIND
    float sway = uMisc.z * uWindAmount * max(pos.y, 0.0) * 0.06;
    float ph = vExtra.w * 6.2831 + wp.x * 0.05 + wp.z * 0.05;
    float t = uCamPos.w;
    wp.x += sway * (sin(t * 1.3 + ph) + 0.35 * sin(t * 3.7 + ph * 2.0));
    wp.z += sway * 0.6 * cos(t * 1.1 + ph);
    // leaf flutter at the tips
    wp.y += sway * 0.15 * sin(t * 6.0 + ph * 5.0 + pos.x * 3.0) * saturate(length(pos.xz) * 0.3);
#endif
    vWorld = wp.xyz;
    mat3 nm = mat3(M);
    vNrm = normalize(nm * nrm);
    vTan = vec4(normalize(nm * tan), aTan.w);
#ifdef WORLD
    vTan = aTan;  // tint + layer passthrough
#endif
    vUV = aUV;
#ifdef SHADOW
    gl_Position = uLightVP * wp;
#else
    gl_Position = uViewProj * wp;
#endif
}
#endif

#ifdef FRAGMENT
in vec3 vWorld;
in vec3 vNrm;
in vec2 vUV;
in vec4 vTan;
in vec4 vExtra;
uniform sampler2DArray uAlbedoArr;
uniform sampler2DArray uNormalArr;
uniform sampler2D uAlbedoTex;
uniform sampler2D uNormalTex;
uniform sampler2D uOrmTex;
uniform int uUseOrm;       // 1 = ORM texture (ao r, rough g, metal b)
uniform int uUseTex;       // 1 = model textures, 0 = material layer
uniform float uLayer;
uniform vec4 uTint;        // rgb tint, a = alpha
uniform float uRough;      // <0 means "use texture"
uniform float uMetal;
uniform vec3 uEmissive;
uniform float uUVScale;
uniform float uFlags;      // written to gEmissive.a (1 = foliage/subsurface, 2 = skin)
uniform float uEmisAlbedo; // 1: emissive is modulated by the albedo (lit windows, signs)

#ifdef SHADOW
void main() {
#ifdef ALPHA
    if (texture(uAlbedoTex, vUV).a < 0.5) discard;
#endif
}
#else
layout(location = 0) out vec4 gAlbedo;
layout(location = 1) out vec4 gNormal;
layout(location = 2) out vec4 gEmissive;

void main() {
#ifdef IMPOSTOR
    {
        vec4 a = texture(uAlbedoTex, vUV);
        if (a.a < 0.5) discard;
        vec3 nm = texture(uNormalTex, vUV).xyz * 2.0 - 1.0;
        float c = vTan.x, s = vTan.y;
        vec3 Nw = normalize(vec3(c * nm.x + s * nm.z, nm.y, -s * nm.x + c * nm.z));
        gAlbedo = vec4(srgbToLinear(a.rgb) * uTint.rgb * vExtra.rgb, 0.85);
        gNormal = vec4(encodeNormal(Nw), 0.8, 0.0);
        gEmissive = vec4(0.0, 0.0, 0.0, uFlags / 4.0);
        return;
    }
#endif
    vec3 N = normalize(vNrm);
    if (!gl_FrontFacing) N = -N;
    vec3 albedo;
    float rough, ao = 1.0, metal = uMetal;
    vec3 tn = vec3(0, 0, 1);
    float layer = uLayer;
    vec3 tint = uTint.rgb * vExtra.rgb;
#ifdef WORLD
    layer = vTan.a;
    tint = vTan.rgb;
#endif
    if (uUseTex == 1) {
        vec4 a = texture(uAlbedoTex, vUV);
#ifdef ALPHA
        if (a.a < 0.5) discard;
#endif
        albedo = srgbToLinear(a.rgb) * tint;
        vec3 nt = texture(uNormalTex, vUV).xyz;
        tn = length(nt) > 0.01 ? nt * 2.0 - 1.0 : vec3(0, 0, 1);
        rough = uRough >= 0.0 ? uRough : 0.6;
        if (uUseOrm == 1) {
            vec3 orm = texture(uOrmTex, vUV).rgb;
            ao = mix(1.0, orm.r, 0.8);
            rough = clamp(orm.g, 0.04, 1.0);
            metal = orm.b;
        }
    } else {
        vec2 uv = vUV * uUVScale;
        vec4 a = texture(uAlbedoArr, vec3(uv, layer));
        vec4 n = texture(uNormalArr, vec3(uv, layer));
        albedo = srgbToLinear(a.rgb) * tint;
        rough = uRough >= 0.0 ? uRough : a.a;
        tn = vec3(n.xy * 2.0 - 1.0, 0.0);
        tn.z = sqrt(saturate(1.0 - dot(tn.xy, tn.xy)));
        ao = n.z;
    }
#ifndef WORLD
    vec3 T = normalize(vTan.xyz - N * dot(N, vTan.xyz));
    vec3 B = cross(N, T) * (vTan.w < 0.0 ? -1.0 : 1.0);
    N = normalize(T * tn.x + B * tn.y + N * tn.z);
#else
    // WORLD meshes have no tangents: derive a frame from screen-space derivatives.
    vec3 dp1 = dFdx(vWorld), dp2 = dFdy(vWorld);
    vec2 duv1 = dFdx(vUV), duv2 = dFdy(vUV);
    vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-12);
    N = normalize(T * invmax * tn.x + B * invmax * tn.y + N * tn.z);
#endif
    // rain wetness on upward-facing surfaces
    float wet = uWeather.y * saturate(N.y) * (uFlags == 2.0 ? 0.0 : 1.0);
    albedo *= mix(1.0, 0.6, wet);
    rough = mix(rough, 0.1, wet * 0.8);

    gAlbedo = vec4(albedo, ao);
    gNormal = vec4(encodeNormal(N), rough, metal);
    gEmissive = vec4(uEmissive * mix(vec3(1.0), albedo, uEmisAlbedo), uFlags / 4.0);
}
#endif
#endif
