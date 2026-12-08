// Instanced billboard particles with procedural shapes, velocity stretching, simple lighting,
// premultiplied alpha output and soft-particle depth fade.
#include "common.glsl"

#ifdef VERTEX
layout(location = 0) in vec4 iPosSize;
layout(location = 1) in vec4 iColor;
layout(location = 2) in vec4 iVelStretch;
layout(location = 3) in vec4 iParams;  // rot, shape, lit, age
out vec2 vUV;
out vec4 vColor;
flat out float vShape;
out float vLit;
out float vViewZ;
out float vAge;
void main() {
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 c = corners[gl_VertexID];
    vec3 right = vec3(uInvView[0]);
    vec3 up = vec3(uInvView[1]);
    float s = iPosSize.w;
    vec3 center = iPosSize.xyz;
    vec3 wp;
    if (iVelStretch.w > 0.0 && length(iVelStretch.xyz) > 0.01) {
        // align the quad with the velocity, facing the camera
        vec3 v = iVelStretch.xyz;
        vec3 toCam = normalize(uCamPos.xyz - center);
        vec3 axis = normalize(v);
        vec3 side = normalize(cross(axis, toCam));
        float len = s + length(v) * iVelStretch.w;
        wp = center + side * c.x * s + axis * c.y * len;
    } else {
        float r = iParams.x;
        vec2 rc = mat2(cos(r), -sin(r), sin(r), cos(r)) * c;
        wp = center + (right * rc.x + up * rc.y) * s;
    }
    vUV = c * 0.5 + 0.5;
    vColor = iColor;
    vShape = iParams.y;
    vLit = iParams.z;
    vAge = iParams.w;
    vec4 vpos = uView * vec4(wp, 1);
    vViewZ = -vpos.z;
    gl_Position = uProj * vpos;
}
#endif

#ifdef FRAGMENT
in vec2 vUV;
in vec4 vColor;
flat in float vShape;
in float vLit;
in float vViewZ;
in float vAge;
out vec4 oColor;
uniform sampler2D uDepth;

void main() {
    vec2 p = vUV * 2.0 - 1.0;
    float r = length(p);
    int shape = int(vShape + 0.5);
    float a;
    float shade = 1.0;  // per-pixel brightness (wing patterns, bodies)
    if (shape == 1) {        // smoke puff: noisy soft disc
        float n = fbm2(vUV * 3.0 + vColor.rg * 7.0 + vAge * 0.6);
        a = smoothstep(1.0, 0.2, r) * smoothstep(0.15, 0.65, n + 0.25 - r * 0.3);
    } else if (shape == 2) { // spark
        a = smoothstep(1.0, 0.0, r);
        a *= a;
    } else if (shape == 3) { // raindrop streak
        a = smoothstep(1.0, 0.3, abs(p.x)) * smoothstep(1.0, 0.6, abs(p.y));
    } else if (shape == 4) { // bubble: bright rim + highlight
        a = smoothstep(1.0, 0.85, r) * smoothstep(0.55, 0.85, r) + smoothstep(0.35, 0.0, length(p - vec2(-0.35, 0.35))) * 0.8;
    } else if (shape == 5) { // flame tongue
        float n = fbm2(vec2(p.x * 2.0, p.y * 1.5 - uCamPos.w * 3.0) + vColor.b * 10.0);
        a = smoothstep(1.0, 0.1, r + n * 0.5 - 0.15) * smoothstep(-1.0, -0.2, p.y + 0.3);
    } else if (shape == 6) { // leaf
        float leaf = abs(p.x) * 1.8 + p.y * p.y;
        a = step(leaf, 0.9);
    } else if (shape == 7) { // butterfly: two wing pairs folding over the body (vAge = flap phase)
        float open = 0.18 + 0.82 * abs(cos(vAge * 3.14159));
        vec2 q = vec2(abs(p.x) / open, p.y);
        float up = length((q - vec2(0.5, 0.26)) / vec2(0.5, 0.44));
        float lo = length((q - vec2(0.34, -0.34)) / vec2(0.32, 0.36));
        float w = min(up, lo);
        float body = length(p / vec2(0.07, 0.5));
        float wing = smoothstep(1.0, 0.88, w) * step(0.05, q.x);
        a = max(wing, smoothstep(1.0, 0.6, body));
        float edge = smoothstep(0.62, 0.9, w);
        float spot = smoothstep(0.13, 0.07, length(q - vec2(0.62, 0.36)));
        float vein = smoothstep(0.035, 0.0, abs(fract(atan(q.y, q.x) * 1.6) - 0.5) * w) * 0.5;
        shade = body < 1.0 ? 0.12 : mix(1.0 - vein, 0.1, edge) + spot * (1.0 - edge) * 1.5;
    } else if (shape == 8) { // fly / mosquito: dark body + blurred wings
        float body = length(p / vec2(0.32, 0.62));
        float wing = length((vec2(abs(p.x), p.y) - vec2(0.5, 0.3)) / vec2(0.5, 0.26));
        float buzz = 0.55 + 0.45 * sin(vAge * 6.2831 * 9.0);
        a = max(smoothstep(1.0, 0.55, body), smoothstep(1.0, 0.4, wing) * 0.35 * buzz);
        shade = body < 1.0 ? 1.0 : 2.2;
    } else if (shape == 9 || shape == 10) { // bird / bat seen from below: flapping wing silhouette
        float flap = sin(vAge * 6.2831);
        float ax = abs(p.x);
        float yc = flap * 0.5 * ax + 0.3 * ax * (1.0 - ax) * (1.0 - 0.5 * flap) - 0.05;
        float th = mix(0.17, 0.035, ax);
        float dy = p.y - yc;
        if (shape == 10) th *= dy < 0.0 ? 0.55 + 0.45 * abs(sin(ax * 10.0)) : 0.8;  // scalloped bat wing
        else if (dy < 0.0) th *= 0.75;
        float wing = (1.0 - smoothstep(th * 0.6, th, abs(dy))) * (1.0 - smoothstep(0.9, 0.98, ax));
        float body = length((p - vec2(0.0, -0.02)) / vec2(0.09, 0.3));
        float tail = shape == 9 ? (1.0 - smoothstep(0.0, 0.08, abs(p.x) - (p.y + 0.55) * 0.25)) * step(-0.55, p.y) * step(p.y, -0.2) : 0.0;
        a = max(max(wing, smoothstep(1.0, 0.7, body)), tail);
        shade = 1.0 - 0.35 * ax;
    } else {
        a = smoothstep(1.0, 0.0, r);
    }
    if (a < 0.003) discard;
    // soft particles
    float sceneZ = linearDepth(texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r);
    float soft = saturate((sceneZ - vViewZ) * 1.5);
    vec3 col = vColor.rgb * shade;
    if (vLit > 0.5) {
        float day = uSunDir.w * smoothstep(-0.1, 0.2, uSunDir.y);
        col *= uSunColor.rgb * day * 0.55 + vec3(0.06, 0.07, 0.09) + uMoonDir.w * vec3(0.03, 0.04, 0.06);
    }
    float alpha = vColor.a * a * soft;
    // premultiplied: additive particles carry alpha 0 (colour still added)
    float add = vColor.a <= 0.0 ? 1.0 : 0.0;
    vec3 rgb = col * (add > 0.5 ? a * soft : alpha);
    oColor = vec4(rgb, alpha);
}
#endif
