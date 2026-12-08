// Physically-based bloom: 13-tap downsample chain (DOWN, with soft threshold + Karis average on
// the first level) and a 9-tap tent upsample (UP, additively blended).
#include "common.glsl"
#include "fullscreen.glsl"

#ifdef FRAGMENT
in vec2 vUV;
out vec4 oColor;
uniform sampler2D uSrc;
uniform vec2 uTexel;
uniform int uFirst;
uniform float uRadius;

vec3 s(vec2 uv) { return texture(uSrc, uv).rgb; }
float karis(vec3 c) { return 1.0 / (1.0 + dot(c, vec3(0.2126, 0.7152, 0.0722))); }

void main() {
#ifdef DOWN
    vec2 t = uTexel;
    vec3 a = s(vUV + t * vec2(-2, 2)), b = s(vUV + t * vec2(0, 2)), c = s(vUV + t * vec2(2, 2));
    vec3 d = s(vUV + t * vec2(-2, 0)), e = s(vUV), f = s(vUV + t * vec2(2, 0));
    vec3 g = s(vUV + t * vec2(-2, -2)), h = s(vUV + t * vec2(0, -2)), i = s(vUV + t * vec2(2, -2));
    vec3 j = s(vUV + t * vec2(-1, 1)), k = s(vUV + t * vec2(1, 1)), l = s(vUV + t * vec2(-1, -1)), m = s(vUV + t * vec2(1, -1));
    vec3 col;
    if (uFirst == 1) {
        vec3 g0 = (a + b + d + e) * 0.25, g1 = (b + c + e + f) * 0.25, g2 = (d + e + g + h) * 0.25, g3 = (e + f + h + i) * 0.25, g4 = (j + k + l + m) * 0.25;
        float w0 = karis(g0), w1 = karis(g1), w2 = karis(g2), w3 = karis(g3), w4 = karis(g4);
        col = (g0 * w0 * 0.125 + g1 * w1 * 0.125 + g2 * w2 * 0.125 + g3 * w3 * 0.125 + g4 * w4 * 0.5) /
              (w0 * 0.125 + w1 * 0.125 + w2 * 0.125 + w3 * 0.125 + w4 * 0.5);
        // soft threshold so only bright areas bloom
        float br = max(col.r, max(col.g, col.b));
        float knee = 0.6, thr = 1.0;
        float soft = clamp(br - thr + knee, 0.0, 2.0 * knee);
        soft = soft * soft / (4.0 * knee + 1e-4);
        col *= max(soft, br - thr) / max(br, 1e-4);
    } else {
        col = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    }
    oColor = vec4(max(col, 0.0), 1);
#else
    vec2 t = uTexel * uRadius;
    vec3 col = s(vUV) * 4.0;
    col += (s(vUV + vec2(-t.x, 0)) + s(vUV + vec2(t.x, 0)) + s(vUV + vec2(0, -t.y)) + s(vUV + vec2(0, t.y))) * 2.0;
    col += s(vUV + vec2(-t.x, -t.y)) + s(vUV + vec2(t.x, -t.y)) + s(vUV + vec2(-t.x, t.y)) + s(vUV + vec2(t.x, t.y));
    oColor = vec4(col / 16.0, 1);
#endif
}
#endif
