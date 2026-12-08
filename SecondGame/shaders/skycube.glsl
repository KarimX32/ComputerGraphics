// Renders one face of the sky cube map (fullscreen triangle, face basis from uniforms).
#include "common.glsl"
#include "atmosphere.glsl"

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
uniform vec3 uFaceX, uFaceY, uFaceZ;  // cube face basis
void main() {
    vec2 uv = vUV * 2.0 - 1.0;
    vec3 dir = normalize(uFaceZ + uv.x * uFaceX + uv.y * uFaceY);
    oColor = vec4(skyRadiance(dir, uSunDir.xyz, uMoonDir.xyz, uWeather.z), 1);
}
#endif
