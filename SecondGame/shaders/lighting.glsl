// Deferred lighting: Cook-Torrance GGX for the sun/moon with cascaded shadow maps, image-based
// ambient (irradiance + prefiltered specular + BRDF LUT), point/spot lights from an SSBO,
// SSAO, foliage transmission, height fog; sky background with sun disc, moon and stars.
#include "common.glsl"

#ifdef VERTEX
out vec2 vUV;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0, 1);
}
#endif

#ifdef FRAGMENT
in vec2 vUV;
out vec4 oColor;
uniform sampler2D uGAlbedo, uGNormal, uGEmissive, uDepth, uSSAO, uBrdfLut, uCloudTex;
uniform sampler2DArrayShadow uShadow;
uniform samplerCube uSky, uIrradiance, uPrefilter;
uniform int uLightCount;
uniform int uShadowsOn;
uniform int uSSAOOn;
uniform int uIBLOn;
uniform int uInCount;          // interior volumes: sky ambient + reflections are blocked inside
uniform vec3 uInMin[4], uInMax[4];
uniform int uCloudsOn;
uniform float uCascadeTexel;

struct Light { vec4 posRadius; vec4 color; vec4 spot; };  // spot: xyz dir, w cos(cutoff) (-2 = point)
layout(std430, binding = 1) buffer Lights { Light lights[]; };

float D_GGX(float NdH, float a) {
    float a2 = a * a;
    float d = NdH * NdH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}
float V_SmithGGX(float NdV, float NdL, float a) {
    float k = a / 2.0;
    return 0.25 / ((NdV * (1.0 - k) + k) * (NdL * (1.0 - k) + k));
}
vec3 F_Schlick(float VdH, vec3 F0) { return F0 + (1.0 - F0) * pow(1.0 - VdH, 5.0); }
vec3 F_SchlickRough(float NdV, vec3 F0, float r) {
    return F0 + (max(vec3(1.0 - r), F0) - F0) * pow(1.0 - NdV, 5.0);
}

vec3 brdf(vec3 N, vec3 V, vec3 L, vec3 albedo, float rough, float metal) {
    vec3 H = normalize(V + L);
    float NdL = saturate(dot(N, L)), NdV = max(dot(N, V), 1e-4), NdH = saturate(dot(N, H)), VdH = saturate(dot(V, H));
    float a = max(rough * rough, 0.002);
    vec3 F0 = mix(vec3(0.04), albedo, metal);
    vec3 F = F_Schlick(VdH, F0);
    vec3 spec = D_GGX(NdH, a) * V_SmithGGX(NdV, NdL, a) * F;
    vec3 kd = (1.0 - F) * (1.0 - metal);
    return (kd * albedo / PI + spec) * NdL;
}

float shadowFactor(vec3 wp, vec3 N, float viewDepth) {
    if (uShadowsOn == 0) return 1.0;
    int c = 0;
    for (int i = 0; i < 3; i++)
        if (viewDepth > uCascadeSplits[i]) c = i + 1;
    if (c > 3) return 1.0;
    float texelWorld = uCascadeTexel * (c == 0 ? 1.0 : c == 1 ? 3.0 : c == 2 ? 9.0 : 27.0);
    vec3 p = wp + N * texelWorld * 1.5;
    vec4 sc = uShadowMat[c] * vec4(p, 1);
    vec3 s = sc.xyz / sc.w * 0.5 + 0.5;
    if (s.x < 0.0 || s.x > 1.0 || s.y < 0.0 || s.y > 1.0 || s.z > 1.0) return 1.0;
    float bias = 0.0004 * float(c + 1);
    float sum = 0.0;
    vec2 ts = vec2(1.0 / 2048.0);
    // 5x5 PCF with a rotated pattern for softer edges
    float ang = hash12(gl_FragCoord.xy) * 6.2831;
    mat2 rot = mat2(cos(ang), -sin(ang), sin(ang), cos(ang));
    for (int y = -2; y <= 2; y++)
        for (int x = -2; x <= 2; x++) {
            vec2 o = rot * vec2(x, y) * ts * 0.9;
            sum += texture(uShadow, vec4(s.xy + o, float(c), s.z - bias));
        }
    float sh = sum / 25.0;
    // fade out at the far end of the last cascade
    float fade = smoothstep(uCascadeSplits[3] * 0.85, uCascadeSplits[3], viewDepth);
    return mix(sh, 1.0, fade);
}

vec3 starField(vec3 d) {
    vec3 p = d * 300.0;
    vec3 i = floor(p);
    float h = fract(sin(dot(i, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
    float star = step(0.9975, h) * smoothstep(0.6, 0.0, length(fract(p) - 0.5));
    float tw = 0.7 + 0.3 * sin(uCamPos.w * 3.0 + h * 50.0);
    return vec3(star * tw) * mix(vec3(0.8, 0.85, 1.0), vec3(1.0, 0.9, 0.7), fract(h * 13.0));
}

vec3 skyColor(vec3 V) {
    vec3 c = textureLod(uSky, V, 0.0).rgb;
    float night = uMisc.y;
    // sun disc
    float sd = dot(V, uSunDir.xyz);
    float sun = smoothstep(0.99985, 0.99993, sd) * step(-0.02, uSunDir.y);
    c += sun * uSunColor.rgb * 60.0 * (1.0 - uWeather.z * 0.95);
    // moon disc + glow
    float md = dot(V, uMoonDir.xyz);
    float moon = smoothstep(0.99955, 0.9997, md);
    float moonShade = 0.75 + 0.25 * vnoise(V.xy * 400.0);
    c += moon * vec3(0.9, 0.92, 1.0) * 1.2 * moonShade * (1.0 - uWeather.z * 0.9) * step(0.0, uMoonDir.y);
    c += pow(saturate(md), 400.0) * vec3(0.05, 0.06, 0.08) * night;
    // stars fade in at night, hidden by clouds
    if (V.y > 0.0) c += starField(V) * night * (1.0 - uWeather.z) * 0.6 * saturate(V.y * 4.0);
    // lightning flash
    c += uWeather.w * vec3(0.6, 0.65, 0.8) * 2.0 * saturate(V.y + 0.2);
    return c;
}

void main() {
    float depth = texture(uDepth, vUV).r;
    vec3 wp = worldFromDepth(vUV, depth);
    vec3 V = normalize(uCamPos.xyz - wp);
    if (depth >= 1.0) {
        vec3 dir = -V;
        vec3 col = skyColor(dir);
        if (uCloudsOn == 1) {
            vec4 cl = texture(uCloudTex, vUV);
            col = col * cl.a + cl.rgb;
        }
        oColor = vec4(col, 1);
        return;
    }
    vec4 g0 = texture(uGAlbedo, vUV);
    vec4 g1 = texture(uGNormal, vUV);
    vec4 g2 = texture(uGEmissive, vUV);
    vec3 albedo = g0.rgb;
    float ao = g0.a;
    vec3 N = decodeNormal(g1.rg);
    float rough = clamp(g1.b, 0.04, 1.0);
    float metal = g1.a;
    float flags = g2.a * 4.0;
    if (uSSAOOn == 1) ao *= texture(uSSAO, vUV).r;

    float viewDepth = -(uView * vec4(wp, 1)).z;
    vec3 col = vec3(0);

    // sun
    vec3 L = uSunDir.xyz;
    float sunVis = smoothstep(-0.05, 0.05, L.y);
    if (sunVis > 0.0) {
        float sh = shadowFactor(wp, N, viewDepth);
        // cloud shadows drifting over the land
        float cloudSh = 1.0 - uWeather.z * 0.7 * smoothstep(0.35, 0.75, fbm2(wp.xz * 0.0015 + uCamPos.w * 0.004));
        vec3 radiance = uSunColor.rgb * uSunDir.w * sunVis * cloudSh;
        if (wp.y < uFog.w) {  // underwater: absorbed by the water column, focused into caustics
            float wd = uFog.w - wp.y;
            radiance *= exp(-vec3(0.32, 0.075, 0.05) * wd) * (0.45 + 1.8 * caustics(wp.xz, uCamPos.w) * exp(-wd * 0.08));
        }
        col += brdf(N, V, L, albedo, rough, metal) * radiance * sh;
        if (flags > 0.5 && flags < 1.5) {  // foliage: light passing through leaves
            float trans = pow(saturate(dot(-V, L)), 4.0) * 0.6 + 0.15;
            col += albedo * radiance * trans * saturate(dot(-N, L) + 0.4) * mix(0.4, 1.0, sh);
        }
    }
    // moon (dim, bluish key light at night)
    vec3 Lm = uMoonDir.xyz;
    if (Lm.y > 0.0) col += brdf(N, V, Lm, albedo, rough, metal) * vec3(0.18, 0.22, 0.32) * uMoonDir.w;

    // image based ambient
    float NdV = max(dot(N, V), 1e-4);
    vec3 F0 = mix(vec3(0.04), albedo, metal);
    vec3 F = F_SchlickRough(NdV, F0, rough);
    vec3 kd = (1.0 - F) * (1.0 - metal);
    vec3 irr = uIBLOn == 1 ? texture(uIrradiance, N).rgb : vec3(0.3, 0.35, 0.4) * uSunDir.w * 0.05;
    vec3 R = reflect(-V, N);
    vec3 pre = uIBLOn == 1 ? textureLod(uPrefilter, R, rough * 4.0).rgb : irr;
    vec2 lut = texture(uBrdfLut, vec2(NdV, rough)).rg;
    // horizon occlusion: reflections pointing into the ground get darker
    float horizon = saturate(1.0 + 1.2 * dot(R, N));
    // indoors: the sky is hidden by walls and ceiling; bounce light stays warm and dim, reflections pick up the room
    float indoor = 0.0;
    for (int k = 0; k < uInCount; k++) {
        vec3 dIn = min(wp - uInMin[k], uInMax[k] - wp);
        indoor = max(indoor, saturate(min(min(dIn.x, dIn.z), dIn.y) / 0.6));
    }
    vec3 roomIrr = vec3(0.55, 0.48, 0.4) * dot(irr, vec3(0.3333)) * 0.55;
    irr = mix(irr, roomIrr, indoor);
    pre = mix(pre, roomIrr * 0.7, indoor);
    vec3 ambient = (kd * irr * albedo + pre * (F * lut.x + lut.y) * horizon * horizon) * ao * uSunColor.w;
    col += ambient;

    // point + spot lights
    for (int i = 0; i < uLightCount; i++) {
        Light l = lights[i];
        vec3 d = l.posRadius.xyz - wp;
        float dist = length(d);
        if (dist > l.posRadius.w) continue;
        vec3 Ll = d / dist;
        float att = pow(saturate(1.0 - pow(dist / l.posRadius.w, 4.0)), 2.0) / (dist * dist + 1.0);
        if (l.spot.w > -1.5) att *= smoothstep(l.spot.w, l.spot.w + 0.08, dot(-Ll, l.spot.xyz));
        col += brdf(N, V, Ll, albedo, rough, metal) * l.color.rgb * l.color.w * att;
    }

    col += g2.rgb;  // emissive

    // lightning lights everything for an instant
    col += albedo * uWeather.w * vec3(0.5, 0.55, 0.7) * saturate(N.y * 0.5 + 0.5);

    // fog (aerial perspective), coloured by the sky in that direction + sun glow
    if (uFog.z < 0.5) {
        float f = fogAmount(uCamPos.xyz, wp);
        vec3 fogCol = textureLod(uSky, normalize(vec3(-V.x, max(-V.y, 0.02), -V.z)), 5.0).rgb;
        fogCol += uSunColor.rgb * uSunDir.w * 0.06 * pow(saturate(dot(-V, uSunDir.xyz)), 8.0);
        col = mix(col, fogCol, f);
    }

    if (uMisc.w > 0.5) {  // G-buffer debug views
        int dv = int(uMisc.w);
        if (dv == 1) col = albedo;
        else if (dv == 2) col = N * 0.5 + 0.5;
        else if (dv == 3) col = vec3(rough);
        else if (dv == 4) col = vec3(ao);
        else if (dv == 5) {
            int c = 0;
            for (int i = 0; i < 3; i++) if (viewDepth > uCascadeSplits[i]) c = i + 1;
            col = albedo * (c == 0 ? vec3(1, .3, .3) : c == 1 ? vec3(.3, 1, .3) : c == 2 ? vec3(.3, .3, 1) : vec3(1, 1, .3));
        } else if (dv == 6) col = vec3(float(uLightCount > 0) * 0.0) + albedo * 0.2 + col * 0.0;
    }
    oColor = vec4(col, 1);
}
#endif
