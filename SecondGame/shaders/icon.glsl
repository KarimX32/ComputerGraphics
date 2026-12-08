// Inventory icon renderer: one item mesh (WorldVertex: per-vertex tint + material layer) lit by a
// studio rig (key, fill, rim, sky/ground ambient) into the icon atlas. Output is sRGB, alpha = coverage.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aCol;  // rgb tint, a = material layer
uniform mat4 uMVP;
uniform mat3 uNrmMat;  // model -> view rotation
out vec3 vN;
out vec2 vUV;
out vec4 vCol;
void main() {
    vN = uNrmMat * aNrm;
    vUV = aUV;
    vCol = aCol;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
#endif

#ifdef FRAGMENT
in vec3 vN;
in vec2 vUV;
in vec4 vCol;
uniform sampler2DArray uAlbedoArr;
uniform sampler2D uAlbedo;
uniform int uUseArr;
uniform int uKind;      // 0 WorldVertex (per-vertex tint + layer), 1 Standard (material tint + texture / layer)
uniform int uHasTex;    // Standard: material albedo texture bound
uniform int uAlphaTest;
uniform vec4 uTint;
uniform float uLayer, uUvScale;
out vec4 oColor;
vec3 srgbToLin(vec3 c) { return pow(c, vec3(2.2)); }
void main() {
    vec3 N = normalize(vN);
    if (!gl_FrontFacing) N = -N;
    vec3 albedo = vCol.rgb;
    float rough = 0.6;
    if (uKind == 1) {
        if (uHasTex == 1) {
            vec4 t = texture(uAlbedo, vUV * uUvScale);
            if (uAlphaTest == 1 && t.a < 0.5) discard;
            albedo = srgbToLin(t.rgb) * uTint.rgb;
            rough = 0.55;
        } else {
            vec4 a = texture(uAlbedoArr, vec3(vUV * uUvScale, uLayer));
            albedo = srgbToLin(a.rgb) * 1.15 * uTint.rgb;
            rough = a.a;
        }
    } else if (uUseArr == 1) {
        vec4 a = texture(uAlbedoArr, vec3(vUV, floor(vCol.a + 0.5)));
        albedo *= srgbToLin(a.rgb) * 1.15;
        rough = a.a;
    }
    // view space: camera looks down -Z
    vec3 V = vec3(0, 0, 1);
    vec3 key = normalize(vec3(-0.45, 0.75, 0.55));
    vec3 fill = normalize(vec3(0.7, 0.1, 0.6));
    vec3 rimL = normalize(vec3(0.3, 0.4, -0.85));
    float dk = max(dot(N, key), 0.0), df = max(dot(N, fill), 0.0);
    float hemi = N.y * 0.5 + 0.5;
    vec3 amb = mix(vec3(0.20, 0.19, 0.18), vec3(0.42, 0.46, 0.52), hemi);
    vec3 col = albedo * (amb + dk * vec3(1.25, 1.18, 1.08) + df * vec3(0.28, 0.32, 0.38));
    // specular (Blinn) from the key light, sharper on smooth surfaces
    vec3 H = normalize(key + V);
    float gloss = mix(90.0, 8.0, clamp(rough, 0.0, 1.0));
    col += pow(max(dot(N, H), 0.0), gloss) * (1.0 - rough) * 0.7;
    // rim light
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0) * max(dot(N, rimL) * 0.5 + 0.5, 0.0);
    col += rim * vec3(0.55, 0.7, 0.85) * 0.6;
    // filmic-ish tone curve + gamma
    col = col / (1.0 + col * 0.25);
    oColor = vec4(pow(clamp(col, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
#endif
