// Underwater volume (camera below the surface): distance absorption + in-scattering with
// depth-dependent colour, volumetric god rays marched toward the surface with caustic
// modulation, and drifting suspended particles. Applied to the HDR image before bloom.
#include "common.glsl"
#include "fullscreen.glsl"

#ifdef FRAGMENT
in vec2 vUV;
out vec4 oColor;
uniform sampler2D uSceneColor;
uniform sampler2D uDepth;
uniform int uGodRays;

void main() {
    float t = uCamPos.w;
    // gentle refraction wobble
    vec2 wob = vec2(sin(vUV.y * 40.0 + t * 2.0), cos(vUV.x * 35.0 + t * 1.7)) * 0.0015;
    vec2 uv = vUV + wob;
    vec3 scene = texture(uSceneColor, uv).rgb;
    float d = texture(uDepth, uv).r;
    vec3 wp = worldFromDepth(uv, d);
    vec3 cam = uCamPos.xyz;
    vec3 ray = wp - cam;
    float dist = d >= 1.0 ? 120.0 : min(length(ray), 120.0);
    vec3 dir = normalize(ray);

    float camDepth = max(uFog.w - cam.y, 0.0);
    float light = uSunDir.w * smoothstep(-0.1, 0.2, uSunDir.y) + 0.03 * uMoonDir.w;
    light *= (1.0 - 0.6 * uWeather.z);
    // scattering colour gets darker and bluer with depth
    vec3 scatter = vec3(0.02, 0.16, 0.20) * exp(-vec3(0.25, 0.06, 0.04) * camDepth) * light;
    vec3 absorb = vec3(0.45, 0.11, 0.075);
    vec3 trans = exp(-absorb * dist);
    vec3 col = scene * trans + scatter * (1.0 - trans);

    // god rays: march along the view ray, sample light shafts via caustics projected from the surface
    if (uGodRays == 1) {
        float shafts = 0.0;
        const int S = 24;
        float stepL = min(dist, 45.0) / float(S);
        float jitter = hash12(gl_FragCoord.xy + fract(t) * 100.0);
        for (int i = 0; i < S; i++) {
            vec3 p = cam + dir * stepL * (float(i) + jitter);
            float pd = max(uFog.w - p.y, 0.0);
            // project along the sun direction to the surface for the shaft pattern
            vec2 sp = p.xz + uSunDir.xz / max(uSunDir.y, 0.2) * pd;
            float c = caustics(sp * 0.35, t * 0.6);
            shafts += c * exp(-pd * 0.05) * exp(-stepL * float(i) * 0.06);
        }
        float view = pow(saturate(dot(dir, normalize(uSunDir.xyz + vec3(0, 0.4, 0)))) * 0.6 + 0.4, 2.0);
        col += vec3(0.25, 0.55, 0.6) * shafts / float(S) * light * view * 1.6 * saturate(dir.y + 0.6);
    }

    // suspended particles (marine snow)
    vec2 g = gl_FragCoord.xy / 3.0;
    float sparkle = step(0.9985, hash12(floor(g + vec2(t * 4.0, t * 9.0) * 0.3)));
    col += sparkle * scatter * 6.0;

    oColor = vec4(col, 1);
}
#endif
