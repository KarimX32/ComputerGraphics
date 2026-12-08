// Terrain: G-buffer pass (default) or depth-only shadow pass (SHADOW).
// Texturing blends PBR layers from the material arrays by biome weights, slope, height and
// water level, with triplanar projection on steep slopes and a macro-variation pass that breaks up tiling.
#include "common.glsl"

#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aBiome;
uniform mat4 uLightVP;
out vec3 vWorld;
out vec3 vNrm;
out vec4 vBiome;
void main() {
    vWorld = aPos;
    vNrm = aNrm;
    vBiome = aBiome;
#ifdef SHADOW
    gl_Position = uLightVP * vec4(aPos, 1);
#else
    gl_Position = uViewProj * vec4(aPos, 1);
#endif
}
#endif

#ifdef FRAGMENT
#ifdef SHADOW
void main() {}
#else
in vec3 vWorld;
in vec3 vNrm;
in vec4 vBiome;
layout(location = 0) out vec4 gAlbedo;    // rgb albedo, a AO
layout(location = 1) out vec4 gNormal;    // rg oct normal, b roughness, a metalness
layout(location = 2) out vec4 gEmissive;  // rgb emissive, a material flags
uniform sampler2DArray uAlbedoArr;
uniform sampler2DArray uNormalArr;
uniform int uLodColors;
uniform vec3 uLodTint;

// Layer indices (must match MatLayer in src/gfx/texture.h)
const float L_SAND = 0.0, L_WETSAND = 1.0, L_GRASS = 2.0, L_JUNGLE = 3.0, L_ROCK = 4.0, L_CLIFF = 5.0,
            L_SEABED = 12.0, L_MUD = 14.0;

struct Mat { vec3 albedo; float rough; vec3 nrm; float ao; float height; };

Mat sampleLayer(float layer, vec2 uv) {
    vec4 a = texture(uAlbedoArr, vec3(uv, layer));
    vec4 n = texture(uNormalArr, vec3(uv, layer));
    Mat m;
    m.albedo = srgbToLinear(a.rgb);
    m.rough = a.a;
    m.nrm = vec3(n.xy * 2.0 - 1.0, 0.0);
    m.nrm.z = sqrt(saturate(1.0 - dot(m.nrm.xy, m.nrm.xy)));
    m.ao = n.z;
    m.height = dot(a.rgb, vec3(0.33));
    return m;
}

// Triplanar sample for cliffs: returns albedo/rough/ao and a world-space normal.
Mat sampleTriplanar(float layer, vec3 p, vec3 N, float scale) {
    vec3 w = pow(abs(N), vec3(4.0));
    w /= (w.x + w.y + w.z);
    Mat mx = sampleLayer(layer, p.zy * scale);
    Mat my = sampleLayer(layer, p.xz * scale);
    Mat mz = sampleLayer(layer, p.xy * scale);
    Mat r;
    r.albedo = mx.albedo * w.x + my.albedo * w.y + mz.albedo * w.z;
    r.rough = mx.rough * w.x + my.rough * w.y + mz.rough * w.z;
    r.ao = mx.ao * w.x + my.ao * w.y + mz.ao * w.z;
    r.height = mx.height * w.x + my.height * w.y + mz.height * w.z;
    // whiteout-blended normals, converted to world space
    vec3 nx = vec3(mx.nrm.xy + N.zy, abs(mx.nrm.z) * N.x);
    vec3 ny = vec3(my.nrm.xy + N.xz, abs(my.nrm.z) * N.y);
    vec3 nz = vec3(mz.nrm.xy + N.xy, abs(mz.nrm.z) * N.z);
    r.nrm = normalize(nx.zyx * w.x + ny.xzy * w.y + nz.xyz * w.z);
    return r;
}

void accumulate(inout Mat acc, inout float wsum, Mat m, float w) {
    if (w <= 0.001) return;
    acc.albedo += m.albedo * w;
    acc.rough += m.rough * w;
    acc.nrm += m.nrm * w;
    acc.ao += m.ao * w;
    wsum += w;
}

// Height-aware weight: layers with a taller texture "height" win at transitions.
float hb(float w, Mat m) { return w * (0.25 + m.height * 1.5); }

void main() {
    vec3 N = normalize(vNrm);
    vec3 P = vWorld;
    float slope = 1.0 - N.y;
    vec2 uv = P.xz * 0.22;
    float macro = fbm2(P.xz * 0.012);
    float macro2 = vnoise(P.xz * 0.05);
    vec2 uvRot = mat2(0.8, -0.6, 0.6, 0.8) * P.xz * 0.051;  // second scale breaks repetition

    float sea = uFog.w;
    float under = smoothstep(sea + 0.3, sea - 1.2, P.y);
    float wetLine = smoothstep(sea - 0.5, sea + 0.4, P.y) * (1.0 - smoothstep(sea + 0.4, sea + 2.2, P.y));

    float wSand = vBiome.x;
    float wJungle = vBiome.y * (1.0 - wSand);
    float wLawn = vBiome.z * (1.0 - wSand);
    float wVolc = vBiome.w;
    float wGrass = max(0.0, 1.0 - wSand - wJungle - wVolc) ;
    float wRock = smoothstep(0.28, 0.45, slope) + wVolc * 0.6;
    float wCliff = smoothstep(0.5, 0.7, slope) + wVolc * 0.4 * smoothstep(0.2, 0.4, slope);

    Mat acc; acc.albedo = vec3(0); acc.rough = 0.0; acc.nrm = vec3(0); acc.ao = 0.0; acc.height = 0.0;
    float wsum = 0.0;

    Mat sand = sampleLayer(L_SAND, uv * 0.8);
    Mat wets = sampleLayer(L_WETSAND, uv * 0.8);
    Mat grass = sampleLayer(L_GRASS, uv);
    Mat jung = sampleLayer(L_JUNGLE, uv * 0.7);
    Mat mud = sampleLayer(L_MUD, uvRot * 2.5);
    Mat seab = sampleLayer(L_SEABED, uv * 0.6);
    // The source grass photo is dry/tan: keep its luminance detail, regrade the hue to green.
    // Lawns are a saturated mown green, wild grass varies toward olive/dry patches.
    {
        float l = dot(grass.albedo, vec3(0.3, 0.59, 0.11)) / 0.24;
        float dry = smoothstep(0.35, 0.8, macro);
        vec3 wild = mix(mix(vec3(0.06, 0.11, 0.03), vec3(0.09, 0.13, 0.04), macro2), vec3(0.17, 0.16, 0.08), dry * 0.7);
        vec3 lawn = mix(vec3(0.055, 0.12, 0.03), vec3(0.085, 0.14, 0.04), macro2);
        grass.albedo = mix(grass.albedo, mix(wild, lawn, wLawn) * l, 0.8);
        grass.albedo *= mix(1.0, 0.72, vnoise(P.xz * 0.21) * 0.6);  // small-scale patchiness
        float lj = dot(jung.albedo, vec3(0.3, 0.59, 0.11));
        jung.albedo = mix(jung.albedo, vec3(0.32, 0.38, 0.16) * lj * 1.6, 0.55);
    }

    float landW = 1.0 - under;
    accumulate(acc, wsum, sand, hb(wSand * landW * (1.0 - wetLine), sand));
    accumulate(acc, wsum, wets, hb(wetLine * 1.5 * landW, wets));
    accumulate(acc, wsum, grass, hb((wGrass + wLawn) * landW * (1.0 - wetLine), grass));
    accumulate(acc, wsum, jung, hb(wJungle * landW * smoothstep(0.3, 0.7, macro + 0.2), jung));
    accumulate(acc, wsum, mud, hb(wJungle * landW * (1.0 - smoothstep(0.3, 0.7, macro + 0.2)), mud));
    accumulate(acc, wsum, seab, hb(under * (0.6 + 0.4 * macro), seab));
    accumulate(acc, wsum, sand, hb(under * (0.4 - 0.4 * macro) + 0.001, sand));
    acc.albedo /= wsum; acc.rough /= wsum; acc.nrm /= wsum; acc.ao /= wsum;

    // tangent-space -> world for the planar layers (tangent = +X, bitangent = +Z on the XZ plane)
    vec3 T = normalize(vec3(1, 0, 0) - N * N.x);
    vec3 Bt = cross(T, N);
    vec3 nW = normalize(T * acc.nrm.x - Bt * acc.nrm.y + N * max(acc.nrm.z, 0.2));

    // rock / cliff on slopes via triplanar
    float rockW = saturate(wRock) * (1.0 - wCliff * 0.5);
    float cliffW = saturate(wCliff);
    if (rockW + cliffW > 0.01) {
        Mat rock = sampleTriplanar(L_ROCK, P, N, 0.18);
        Mat cliff = sampleTriplanar(L_CLIFF, P, N, 0.09);
        float rw = rockW * (0.6 + rock.height);
        float cw = cliffW * (0.6 + cliff.height);
        float tot = 1.0 + rw + cw;
        acc.albedo = (acc.albedo + rock.albedo * rw + cliff.albedo * cw) / tot;
        acc.rough = (acc.rough + rock.rough * rw + cliff.rough * cw) / tot;
        acc.ao = (acc.ao + rock.ao * rw + cliff.ao * cw) / tot;
        nW = normalize(nW + rock.nrm * rw + cliff.nrm * cw);
    }

    // wetness: darker + glossier (rain, waterline)
    float wet = max(uWeather.y * landW * (1.0 - slope), wetLine) ;
    acc.albedo *= mix(1.0, 0.55, wet);
    acc.rough = mix(acc.rough, 0.12, wet * 0.85);

    if (uLodColors == 1) acc.albedo = mix(acc.albedo, uLodTint, 0.6);

    gAlbedo = vec4(acc.albedo, acc.ao);
    gNormal = vec4(encodeNormal(nW), acc.rough, 0.0);
    gEmissive = vec4(0.0, 0.0, 0.0, 0.0);
}
#endif
#endif
