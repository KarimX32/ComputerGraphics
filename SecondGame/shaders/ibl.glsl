// Image-based lighting pre-computation from the sky cube map:
//   default:  GGX prefiltered specular for one mip (uRoughness)
//   IRRADIANCE: cosine-weighted diffuse irradiance
//   BRDF_LUT:   split-sum BRDF integration table (2D)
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
uniform samplerCube uEnv;
uniform vec3 uFaceX, uFaceY, uFaceZ;
uniform float uRoughness;

float radicalInverse(uint b) {
    b = (b << 16u) | (b >> 16u);
    b = ((b & 0x55555555u) << 1u) | ((b & 0xAAAAAAAAu) >> 1u);
    b = ((b & 0x33333333u) << 2u) | ((b & 0xCCCCCCCCu) >> 2u);
    b = ((b & 0x0F0F0F0Fu) << 4u) | ((b & 0xF0F0F0F0u) >> 4u);
    b = ((b & 0x00FF00FFu) << 8u) | ((b & 0xFF00FF00u) >> 8u);
    return float(b) * 2.3283064365386963e-10;
}
vec2 hammersley(uint i, uint n) { return vec2(float(i) / float(n), radicalInverse(i)); }
vec3 importanceGGX(vec2 xi, vec3 N, float rough) {
    float a = rough * rough;
    float phi = 2.0 * PI * xi.x;
    float cosT = sqrt((1.0 - xi.y) / (1.0 + (a * a - 1.0) * xi.y));
    float sinT = sqrt(1.0 - cosT * cosT);
    vec3 H = vec3(cos(phi) * sinT, sin(phi) * sinT, cosT);
    vec3 up = abs(N.z) < 0.999 ? vec3(0, 0, 1) : vec3(1, 0, 0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    return normalize(T * H.x + B * H.y + N * H.z);
}
float gSchlick(float NdV, float rough) {
    float k = rough * rough / 2.0;
    return NdV / (NdV * (1.0 - k) + k);
}

void main() {
#ifdef BRDF_LUT
    float NdV = max(vUV.x, 1e-3), rough = vUV.y;
    vec3 V = vec3(sqrt(1.0 - NdV * NdV), 0, NdV);
    float A = 0.0, B = 0.0;
    const uint S = 256u;
    for (uint i = 0u; i < S; i++) {
        vec3 H = importanceGGX(hammersley(i, S), vec3(0, 0, 1), rough);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);
        float NdL = saturate(L.z), NdH = saturate(H.z), VdH = saturate(dot(V, H));
        if (NdL > 0.0) {
            float G = gSchlick(NdV, rough) * gSchlick(NdL, rough);
            float Gv = G * VdH / (NdH * NdV);
            float Fc = pow(1.0 - VdH, 5.0);
            A += (1.0 - Fc) * Gv;
            B += Fc * Gv;
        }
    }
    oColor = vec4(A / float(S), B / float(S), 0, 1);
#else
    vec2 uv = vUV * 2.0 - 1.0;
    vec3 N = normalize(uFaceZ + uv.x * uFaceX + uv.y * uFaceY);
#ifdef IRRADIANCE
    vec3 up = abs(N.y) < 0.999 ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    vec3 sum = vec3(0);
    float n = 0.0;
    for (float phi = 0.0; phi < 2.0 * PI; phi += 0.15) {
        for (float th = 0.0; th < 0.5 * PI; th += 0.1) {
            vec3 t = vec3(sin(th) * cos(phi), sin(th) * sin(phi), cos(th));
            vec3 s = t.x * T + t.y * B + t.z * N;
            sum += textureLod(uEnv, s, 2.0).rgb * cos(th) * sin(th);
            n += 1.0;
        }
    }
    oColor = vec4(PI * sum / n, 1);
#else
    vec3 V = N;
    vec3 sum = vec3(0);
    float w = 0.0;
    const uint S = 96u;
    for (uint i = 0u; i < S; i++) {
        vec3 H = importanceGGX(hammersley(i, S), N, uRoughness);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);
        float NdL = dot(N, L);
        if (NdL > 0.0) {
            sum += textureLod(uEnv, L, uRoughness * 4.0).rgb * NdL;
            w += NdL;
        }
    }
    oColor = vec4(sum / max(w, 1e-4), 1);
#endif
#endif
}
#endif
