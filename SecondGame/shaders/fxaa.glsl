// FXAA 3.11-style edge anti-aliasing on the tone-mapped image.
#include "fullscreen.glsl"

#ifdef FRAGMENT
in vec2 vUV;
out vec4 oColor;
uniform sampler2D uSrc;
uniform vec2 uTexel;
uniform int uOn;

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
float saturate(float x) { return clamp(x, 0.0, 1.0); }

void main() {
    vec3 cM = texture(uSrc, vUV).rgb;
    if (uOn == 0) { oColor = vec4(cM, 1); return; }
    float lM = luma(cM);
    float lN = luma(texture(uSrc, vUV + vec2(0, uTexel.y)).rgb);
    float lS = luma(texture(uSrc, vUV - vec2(0, uTexel.y)).rgb);
    float lE = luma(texture(uSrc, vUV + vec2(uTexel.x, 0)).rgb);
    float lW = luma(texture(uSrc, vUV - vec2(uTexel.x, 0)).rgb);
    float lMin = min(lM, min(min(lN, lS), min(lE, lW)));
    float lMax = max(lM, max(max(lN, lS), max(lE, lW)));
    float range = lMax - lMin;
    if (range < max(0.0312, lMax * 0.125)) { oColor = vec4(cM, 1); return; }
    float lNW = luma(texture(uSrc, vUV + vec2(-uTexel.x, uTexel.y)).rgb);
    float lNE = luma(texture(uSrc, vUV + uTexel).rgb);
    float lSW = luma(texture(uSrc, vUV - uTexel).rgb);
    float lSE = luma(texture(uSrc, vUV + vec2(uTexel.x, -uTexel.y)).rgb);
    float edgeH = abs(lNW + lNE - 2.0 * lN) + 2.0 * abs(lW + lE - 2.0 * lM) + abs(lSW + lSE - 2.0 * lS);
    float edgeV = abs(lNW + lSW - 2.0 * lW) + 2.0 * abs(lN + lS - 2.0 * lM) + abs(lNE + lSE - 2.0 * lE);
    bool horiz = edgeH >= edgeV;
    float l1 = horiz ? lS : lW, l2 = horiz ? lN : lE;
    float g1 = abs(l1 - lM), g2 = abs(l2 - lM);
    float stepL = horiz ? uTexel.y : uTexel.x;
    if (g1 >= g2) stepL = -stepL;
    vec2 uv = vUV;
    if (horiz) uv.y += stepL * 0.5; else uv.x += stepL * 0.5;
    float avg = 0.25 * (lN + lS + lE + lW) + 0.0 * (lNW + lNE + lSW + lSE);
    float sub = saturate(abs(avg - lM) / range);
    float blend = smoothstep(0.0, 1.0, sub);
    blend = blend * blend * 0.75;
    vec2 off = horiz ? vec2(0, stepL * blend) : vec2(stepL * blend, 0);
    oColor = vec4(texture(uSrc, vUV + off).rgb, 1);
}
#endif
