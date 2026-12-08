// Ocean surface (forward pass after lighting).
// Vertex: camera-centred radial grid displaced by 8 Gerstner waves (same maths as buoyancy).
// Fragment: analytic + detail normals, Fresnel reflection (screen-space ray march with sky
// fallback), refraction with wavelength-dependent absorption, sun glint, subsurface tint on crests,
// shore foam from scene depth, whitecaps, fog. From below: Snell's window + total internal reflection.
#include "common.glsl"

#ifdef VERTEX
layout(location = 0) in vec3 aPos;
uniform vec2 uGridOrigin;
out vec3 vWorld;
out vec3 vGNrm;
out float vCrest;
out float vFade;
void main() {
    vec2 xz = uGridOrigin + aPos.xz;
    float dist = length(aPos.xz);
    float fade = 1.0 - smoothstep(900.0, 2600.0, dist);
    vec3 n;
    float crest;
    vec3 off = gerstnerOffset(xz, uWaveInfo.z, n, crest);
    off *= fade;
    vec3 wp = vec3(xz.x, uFog.w, xz.y) + off;
    vWorld = wp;
    vGNrm = normalize(mix(vec3(0, 1, 0), n, fade));
    vCrest = crest * fade;
    vFade = fade;
    gl_Position = uViewProj * vec4(wp, 1);
}
#endif

#ifdef FRAGMENT
in vec3 vWorld;
in vec3 vGNrm;
in float vCrest;
in float vFade;
out vec4 oColor;
uniform sampler2D uSceneColor;
uniform sampler2D uSceneDepth;
uniform samplerCube uSky;
uniform samplerCube uPrefilter;
uniform int uSSROn;

vec2 noiseGrad(vec2 p) {
    float e = 0.05;
    float c = fbm2(p);
    return vec2(fbm2(p + vec2(e, 0)) - c, fbm2(p + vec2(0, e)) - c) / e;
}

vec3 sceneAt(vec2 uv) { return textureLod(uSceneColor, uv, 0.0).rgb; }

// Short screen-space reflection march; returns rgb + confidence.
vec4 ssr(vec3 wp, vec3 R) {
    vec3 p = wp;
    float stepLen = 1.5;
    for (int i = 0; i < 28; i++) {
        p += R * stepLen;
        stepLen *= 1.12;
        vec4 cs = uViewProj * vec4(p, 1);
        vec3 ndc = cs.xyz / cs.w;
        vec2 uv = ndc.xy * 0.5 + 0.5;
        if (cs.w <= 0.0 || any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) break;
        float sd = texture(uSceneDepth, uv).r;
        float rayD = ndc.z * 0.5 + 0.5;
        if (sd < 1.0 && rayD > sd) {
            float thick = linearDepth(rayD) - linearDepth(sd);
            if (thick < stepLen * 2.5) {
                vec2 edge = smoothstep(vec2(0.0), vec2(0.12), uv) * smoothstep(vec2(0.0), vec2(0.12), 1.0 - uv);
                return vec4(sceneAt(uv), edge.x * edge.y);
            }
            break;
        }
    }
    return vec4(0);
}

float foamPattern(vec2 xz, float t) {
    float a = fbm2(xz * 0.35 + vec2(t * 0.05, t * 0.03));
    float b = fbm2(xz * 1.3 - vec2(t * 0.08, -t * 0.06));
    return saturate(a * 0.6 + b * 0.6 - 0.15);
}

void main() {
    float t = uCamPos.w;
    vec3 V = normalize(uCamPos.xyz - vWorld);
    float dist = length(uCamPos.xyz - vWorld);
    bool below = uFog.z > 0.5;

    // detail normals: two scrolling noise layers, weaker in the distance
    float detailFade = 1.0 - smoothstep(60.0, 600.0, dist);
    vec2 g1 = noiseGrad(vWorld.xz * 0.18 + vec2(t * 0.06, t * 0.04));
    vec2 g2 = noiseGrad(vWorld.xz * 0.55 + vec2(-t * 0.09, t * 0.07));
    vec2 g = (g1 * 0.35 + g2 * 0.18) * detailFade * (0.6 + uWaveInfo.y * 0.4);
    vec3 N = normalize(vGNrm + vec3(-g.x, 0.0, -g.y));
    if (below) N = -N;

    vec2 suv = gl_FragCoord.xy * uScreen.zw;
    float sceneD = texture(uSceneDepth, suv).r;
    float waterLin = linearDepth(gl_FragCoord.z);

    // ---- refraction ----
    vec2 ruv = suv + N.xz * 0.035 * detailFade;
    float rD = texture(uSceneDepth, ruv).r;
    if (linearDepth(rD) < waterLin) { ruv = suv; rD = sceneD; }  // object in front of the water
    vec3 refr = sceneAt(ruv);
    float thickness = rD >= 1.0 ? 500.0 : max(linearDepth(rD) - waterLin, 0.0);
    vec3 absorb = vec3(0.42, 0.085, 0.055);
    vec3 trans = exp(-absorb * thickness);
    float dayLight = uSunDir.w * smoothstep(-0.1, 0.2, uSunDir.y) + uMoonDir.w * 0.02;
    vec3 deep = vec3(0.004, 0.028, 0.045) * (dayLight * 0.9 + 0.02) * (1.0 - uWeather.z * 0.5);
    vec3 shallowTint = vec3(0.02, 0.12, 0.11) * dayLight;
    vec3 water = refr * trans + mix(shallowTint, deep, saturate(thickness / 12.0)) * (1.0 - trans);

    // ---- reflection ----
    vec3 R = reflect(-V, N);
    vec3 refl;
    if (!below) {
        R.y = abs(R.y);
        refl = textureLod(uPrefilter, R, 0.4).rgb;
        if (uSSROn == 1 && dist < 700.0) {
            vec4 s = ssr(vWorld, R);
            refl = mix(refl, s.rgb, s.a);
        }
        // sun glint
        vec3 H = normalize(V + uSunDir.xyz);
        float spec = pow(saturate(dot(N, H)), 900.0) * 60.0 + pow(saturate(dot(N, H)), 120.0) * 1.5;
        refl += uSunColor.rgb * uSunDir.w * spec * smoothstep(-0.02, 0.05, uSunDir.y) * (1.0 - uWeather.z * 0.9);
        vec3 Hm = normalize(V + uMoonDir.xyz);
        refl += vec3(0.6, 0.7, 0.9) * pow(saturate(dot(N, Hm)), 500.0) * 6.0 * uMoonDir.w * step(0.0, uMoonDir.y);
    } else {
        refl = deep * 0.6;  // total internal reflection shows the water body
    }

    float NdV = saturate(dot(N, V));
    float F = 0.02 + 0.98 * pow(1.0 - NdV, 5.0);
    if (below) {
        // Snell's window: refraction only within ~48.6 degrees of the normal
        float cosCrit = 0.66;
        F = NdV > cosCrit ? 0.02 + 0.98 * pow(1.0 - (NdV - cosCrit) / (1.0 - cosCrit), 5.0) * 0.3 : 1.0;
        refr = sceneAt(ruv);
        water = refr;
    }
    vec3 col = mix(water, refl, F);

    // ---- subsurface glow on backlit crests ----
    float sss = pow(saturate(dot(-V, uSunDir.xyz) + 0.3), 3.0) * saturate(vCrest * 2.0 + 0.3);
    col += vec3(0.02, 0.18, 0.15) * sss * uSunDir.w * 0.25 * vFade;

    // ---- foam: shoreline + whitecaps ----
    if (!below) {
        float shore = 1.0 - smoothstep(0.0, 1.6, thickness);
        float wave = 0.5 + 0.5 * sin(t * 1.4 - thickness * 3.0);
        float caps = smoothstep(0.55, 0.9, vCrest + uWaveInfo.w * 0.3) * uWaveInfo.w;
        float fp = foamPattern(vWorld.xz, t);
        float foam = saturate((shore * (0.6 + 0.4 * wave) + caps) * fp * 2.2);
        vec3 foamCol = vec3(0.9) * (uSunColor.rgb * uSunDir.w * saturate(uSunDir.y + 0.1) * 0.35 + 0.12 * dayLight + 0.01);
        col = mix(col, foamCol, foam * 0.85);
    }

    if (!below) {
        float f = fogAmount(uCamPos.xyz, vWorld);
        vec3 fogCol = textureLod(uSky, normalize(vec3(-V.x, max(-V.y, 0.02), -V.z)), 5.0).rgb;
        fogCol += uSunColor.rgb * uSunDir.w * 0.06 * pow(saturate(dot(-V, uSunDir.xyz)), 8.0);
        col = mix(col, fogCol, f);
    }
    oColor = vec4(col, 1);
}
#endif
