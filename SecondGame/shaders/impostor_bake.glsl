// Renders one model view into an impostor atlas frame: albedo+alpha and model-space normal.
#ifdef VERTEX
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUV;
uniform mat4 uVP;
out vec3 vPos;
out vec3 vNrm;
out vec2 vUV;
void main() {
    vPos = aPos;
    vNrm = aNrm;
    vUV = aUV;
    gl_Position = uVP * vec4(aPos, 1);
}
#endif

#ifdef FRAGMENT
in vec3 vPos;
in vec3 vNrm;
in vec2 vUV;
uniform sampler2D uAlbedoTex;
uniform int uUseTex;
uniform int uFoliage;
uniform vec4 uTint;
uniform vec3 uViewDir;      // model space, from object toward the viewer
uniform vec3 uCanopyCenter; // model space
layout(location = 0) out vec4 oAlbedo;
layout(location = 1) out vec4 oNormal;
void main() {
    vec4 a = uUseTex == 1 ? texture(uAlbedoTex, vUV) : vec4(1);
    if (a.a < 0.5) discard;
    vec3 n = normalize(vNrm);
    if (dot(n, uViewDir) < 0.0) n = -n;
    if (uFoliage == 1) {
        // leaves: round, canopy-shaped normals light the impostor like a volume
        vec3 c = normalize(vPos - uCanopyCenter + vec3(0, 0.001, 0));
        n = normalize(mix(n, c, 0.65));
    }
    oAlbedo = vec4(a.rgb * uTint.rgb, 1.0);
    oNormal = vec4(n * 0.5 + 0.5, 1.0);
}
#endif
