// Screen-space ambient occlusion (normal-oriented hemisphere, half resolution) and its
// depth-aware blur (BLUR variant).
#include "common.glsl"
#include "fullscreen.glsl"

#ifdef FRAGMENT
in vec2 vUV;
out vec4 oColor;
uniform sampler2D uDepth;
uniform sampler2D uGNormal;
uniform sampler2D uSrc;
uniform vec2 uDir;

#ifdef BLUR
void main() {
    float c = linearDepth(texture(uDepth, vUV).r);
    float sum = 0.0, w = 0.0;
    for (int i = -4; i <= 4; i++) {
        vec2 uv = vUV + uDir * float(i);
        float d = linearDepth(texture(uDepth, uv).r);
        float wt = exp(-abs(d - c) / (c * 0.05 + 0.05)) * (1.0 - abs(float(i)) / 5.0);
        sum += texture(uSrc, uv).r * wt;
        w += wt;
    }
    oColor = vec4(sum / max(w, 1e-4));
}
#else
void main() {
    float d = texture(uDepth, vUV).r;
    if (d >= 1.0) { oColor = vec4(1); return; }
    vec3 P = worldFromDepth(vUV, d);
    vec3 N = decodeNormal(texture(uGNormal, vUV).rg);
    float lin = linearDepth(d);
    float radius = clamp(lin * 0.04, 0.4, 3.0);
    float ang = hash12(gl_FragCoord.xy) * 6.2831;
    vec3 up = abs(N.y) < 0.99 ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    float occ = 0.0;
    const int S = 12;
    for (int i = 0; i < S; i++) {
        float fi = float(i) + 0.5;
        float a = ang + fi * 2.399;
        float r = sqrt(fi / float(S));
        float h = sqrt(1.0 - r * r);
        vec3 s = P + (T * cos(a) * r + B * sin(a) * r + N * h) * radius * mix(0.2, 1.0, fract(fi * 0.618 + ang));
        vec4 cs = uViewProj * vec4(s, 1);
        vec2 suv = cs.xy / cs.w * 0.5 + 0.5;
        float sd = linearDepth(texture(uDepth, suv).r);
        float sl = cs.w;
        float range = smoothstep(0.0, 1.0, radius / abs(lin - sd));
        occ += (sd < sl - 0.05 ? 1.0 : 0.0) * range;
    }
    float ao = 1.0 - occ / float(S);
    oColor = vec4(pow(saturate(ao), 1.6));
}
#endif
#endif
