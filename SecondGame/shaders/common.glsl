// Shared declarations for every Deep Current shader.

layout(std140) uniform FrameUBO {
    mat4 uView, uProj, uViewProj, uInvView, uInvProj, uInvViewProj, uPrevViewProj;
    mat4 uShadowMat[4];
    vec4 uCascadeSplits;  // view-space far distance of each cascade
    vec4 uCamPos;         // xyz camera, w time (s)
    vec4 uSunDir;         // xyz direction TO the sun, w sun intensity
    vec4 uSunColor;       // rgb, w ambient (IBL) intensity
    vec4 uMoonDir;        // xyz direction to moon, w moon intensity
    vec4 uFog;            // x density, y height falloff, z camera underwater (0/1), w sea level
    vec4 uScreen;         // xy size, zw 1/size
    vec4 uWeather;        // x rain, y wetness, z cloud cover, w lightning flash
    vec4 uWaves[8];       // xy direction, z steepness, w wavelength
    vec4 uWaveInfo;       // x count, y amplitude scale, z time, w foam amount
    vec4 uMisc;           // x exposure, y night factor, z wind strength, w debug view id
};

const float PI = 3.14159265359;

float saturate(float x) { return clamp(x, 0.0, 1.0); }
vec3 saturate(vec3 x) { return clamp(x, 0.0, 1.0); }
vec3 srgbToLinear(vec3 c) { return pow(c, vec3(2.2)); }

// Octahedral normal encoding (2 channels).
vec2 octWrap(vec2 v) { return (1.0 - abs(v.yx)) * vec2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0); }
vec2 encodeNormal(vec3 n) {
    n /= (abs(n.x) + abs(n.y) + abs(n.z));
    n.xy = n.z >= 0.0 ? n.xy : octWrap(n.xy);
    return n.xy * 0.5 + 0.5;
}
vec3 decodeNormal(vec2 f) {
    f = f * 2.0 - 1.0;
    vec3 n = vec3(f.x, f.y, 1.0 - abs(f.x) - abs(f.y));
    float t = saturate(-n.z);
    n.xy += vec2(n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
    return normalize(n);
}

vec3 worldFromDepth(vec2 uv, float depth) {
    vec4 ndc = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 w = uInvViewProj * ndc;
    return w.xyz / w.w;
}
float linearDepth(float depth) {
    float z = depth * 2.0 - 1.0;
    float n = uProj[3][2] / (uProj[2][2] - 1.0);
    float f = uProj[3][2] / (uProj[2][2] + 1.0);
    return 2.0 * n * f / (f + n - z * (f - n));
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}
float fbm2(vec2 p) {
    float s = 0.0, a = 0.5;
    for (int i = 0; i < 4; i++) { s += a * vnoise(p); p *= 2.03; a *= 0.5; }
    return s;
}

// ---- Gerstner ocean (identical maths in src/world/ocean.cpp, used for buoyancy) ----
vec3 gerstnerOffset(vec2 xz, float t, out vec3 nrm, out float crest) {
    vec3 off = vec3(0);
    vec3 T = vec3(1, 0, 0), B = vec3(0, 0, 1);
    crest = 0.0;
    int count = int(uWaveInfo.x);
    for (int i = 0; i < 8; i++) {
        if (i >= count) break;
        vec4 w = uWaves[i];
        vec2 d = normalize(w.xy);
        float k = 2.0 * PI / w.w;
        float c = sqrt(9.81 / k);
        float s = w.z * uWaveInfo.y;
        float a = s / k;
        float f = k * (dot(d, xz) - c * t);
        float sf = sin(f), cf = cos(f);
        off += vec3(d.x * a * cf, a * sf, d.y * a * cf);
        T += vec3(-d.x * d.x * s * sf, d.x * s * cf, -d.x * d.y * s * sf);
        B += vec3(-d.x * d.y * s * sf, d.y * s * cf, -d.y * d.y * s * sf);
        crest += s * sf;
    }
    nrm = normalize(cross(B, T));
    return off;
}

// Animated caustics: two layers of warped cellular noise, sharpened.
float cellular(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    float d = 8.0;
    for (int y = -1; y <= 1; y++)
        for (int x = -1; x <= 1; x++) {
            vec2 o = vec2(x, y);
            vec2 r = o + vec2(hash12(i + o), hash12(i + o + 17.3)) - f;
            d = min(d, dot(r, r));
        }
    return sqrt(d);
}
float caustics(vec2 xz, float t) {
    vec2 p = xz * 0.35;
    vec2 w = vec2(vnoise(p * 0.7 + t * 0.15), vnoise(p * 0.7 - t * 0.12 + 7.0));
    float c1 = cellular(p + w * 1.5 + t * 0.2);
    float c2 = cellular(p * 1.3 - w + vec2(t * -0.17, t * 0.11));
    float c = pow(1.0 - min(c1, c2), 6.0);
    return c;
}

// Exponential height fog toward a colour taken from the sky.
float fogAmount(vec3 camPos, vec3 wp) {
    vec3 d = wp - camPos;
    float dist = length(d);
    float dens = uFog.x;
    float fall = uFog.y;
    float h0 = max(camPos.y, 0.0);
    float dy = d.y;
    float fogInt = dens * exp(-fall * h0) * (abs(dy) > 0.01 ? (1.0 - exp(-fall * dy)) / (fall * dy) : 1.0);
    return 1.0 - exp(-dist * fogInt);
}
