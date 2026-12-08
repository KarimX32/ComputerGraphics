// Final composite: bloom add, auto exposure, ACES filmic tone mapping, then camera/story
// effects: eyelid blink + blackout, damage and low-needs vignette, rain drops on the lens,
// chromatic aberration (crash), film grain, colour grading, fade.
#include "common.glsl"
#include "fullscreen.glsl"

#ifdef FRAGMENT
in vec2 vUV;
out vec4 oColor;
uniform sampler2D uHDR;
uniform sampler2D uBloom;
uniform float uBloomStrength;
uniform float uExposure;
uniform float uBlink;       // 0 open .. 1 closed
uniform float uFade;        // 0 none .. 1 black
uniform float uDamage;      // red vignette
uniform float uNeeds;       // desaturate + dark vignette when hungry/thirsty/cold
uniform float uAberration;  // crash / concussion
uniform float uGrain;
uniform float uLensRain;
uniform float uSaturation;
uniform int uTonemapOn;

vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec2 rainOffset(vec2 uv, float t) {
    vec2 grid = vec2(18.0, 10.0);
    vec2 cell = floor(uv * grid);
    vec2 f = fract(uv * grid) - 0.5;
    float h = hash12(cell);
    float life = fract(t * 0.25 + h);
    vec2 c = vec2(hash12(cell + 3.1) - 0.5, 0.25 - life * 0.6) * 0.6;
    float r = 0.08 + 0.1 * hash12(cell + 7.7);
    float dd = length((f - c) * vec2(1.0, 0.8));
    float drop = smoothstep(r, r * 0.4, dd) * step(0.45, h);
    return (f - c) * drop * 0.06;
}

void main() {
    vec2 uv = vUV;
    float t = uCamPos.w;
    if (uLensRain > 0.0) uv += rainOffset(vUV, t) * uLensRain;
    vec3 hdr;
    if (uAberration > 0.0) {
        vec2 dir = (uv - 0.5) * uAberration * 0.02;
        hdr = vec3(texture(uHDR, uv + dir).r, texture(uHDR, uv).g, texture(uHDR, uv - dir).b);
    } else {
        hdr = texture(uHDR, uv).rgb;
    }
    hdr += texture(uBloom, uv).rgb * uBloomStrength;
    vec3 col = hdr * uExposure;
    col = uTonemapOn == 1 ? aces(col) : saturate(col);
    col = pow(col, vec3(1.0 / 2.2));

    // grading
    float l = dot(col, vec3(0.299, 0.587, 0.114));
    col = mix(vec3(l), col, uSaturation * (1.0 - uNeeds * 0.6));
    col = mix(col, col * col * (3.0 - 2.0 * col), 0.25);  // subtle contrast S-curve

    // vignettes
    vec2 q = vUV - 0.5;
    float vig = 1.0 - dot(q, q) * 0.55;
    col *= vig;
    float edge = smoothstep(0.15, 0.75, length(q));
    col = mix(col, vec3(0.45, 0.0, 0.0), uDamage * edge * 0.75);
    col *= 1.0 - uNeeds * edge * 0.6;

    // eyelids: two curved lids closing from top and bottom
    if (uBlink > 0.001) {
        float y = vUV.y - 0.5;
        float lid = 0.5 * (1.0 - uBlink) + 0.06 * (1.0 - 4.0 * q.x * q.x) * (1.0 - uBlink);
        float soft = 0.04 + 0.05 * (1.0 - uBlink);
        float open = smoothstep(lid + soft, lid - soft, abs(y));
        col *= open;
        col = mix(col, col * vec3(1.0, 0.85, 0.8), uBlink * 0.4);  // light through eyelids
    }

    // grain
    float n = hash12(gl_FragCoord.xy + fract(t * 13.0) * 1000.0) - 0.5;
    col += n * uGrain;

    col *= 1.0 - uFade;
    oColor = vec4(col, 1);
}
#endif
