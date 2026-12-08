// Physically based single-scattering atmosphere (Rayleigh + Mie), ray-marched.
// Used to render the sky into a cube map a few times per second; the cube map then feeds the
// background, fog colour and image-based lighting.

vec2 rsi(vec3 r0, vec3 rd, float sr) {
    float a = dot(rd, rd);
    float b = 2.0 * dot(rd, r0);
    float c = dot(r0, r0) - sr * sr;
    float d = b * b - 4.0 * a * c;
    if (d < 0.0) return vec2(1e5, -1e5);
    return vec2((-b - sqrt(d)) / (2.0 * a), (-b + sqrt(d)) / (2.0 * a));
}

vec3 atmosphere(vec3 r, vec3 pSun, float iSun) {
    const int iSteps = 16;
    const int jSteps = 8;
    const vec3 r0 = vec3(0, 6372e3, 0);
    const float rPlanet = 6371e3, rAtmos = 6471e3;
    const vec3 kRlh = vec3(5.5e-6, 13.0e-6, 22.4e-6);
    const float kMie = 21e-6, shRlh = 8e3, shMie = 1.2e3, g = 0.758;
    pSun = normalize(pSun);
    r = normalize(r);
    vec2 p = rsi(r0, r, rAtmos);
    if (p.x > p.y) return vec3(0);
    p.y = min(p.y, rsi(r0, r, rPlanet).x);
    float iStep = (p.y - p.x) / float(iSteps);
    float iTime = 0.0;
    vec3 totalRlh = vec3(0), totalMie = vec3(0);
    float iOdRlh = 0.0, iOdMie = 0.0;
    float mu = dot(r, pSun), mumu = mu * mu, gg = g * g;
    float pRlh = 3.0 / (16.0 * PI) * (1.0 + mumu);
    float pMie = 3.0 / (8.0 * PI) * ((1.0 - gg) * (mumu + 1.0)) / (pow(1.0 + gg - 2.0 * mu * g, 1.5) * (2.0 + gg));
    for (int i = 0; i < iSteps; i++) {
        vec3 iPos = r0 + r * (iTime + iStep * 0.5);
        float iH = length(iPos) - rPlanet;
        float odR = exp(-iH / shRlh) * iStep, odM = exp(-iH / shMie) * iStep;
        iOdRlh += odR;
        iOdMie += odM;
        float jStep = rsi(iPos, pSun, rAtmos).y / float(jSteps);
        float jTime = 0.0, jOdRlh = 0.0, jOdMie = 0.0;
        for (int j = 0; j < jSteps; j++) {
            vec3 jPos = iPos + pSun * (jTime + jStep * 0.5);
            float jH = length(jPos) - rPlanet;
            jOdRlh += exp(-jH / shRlh) * jStep;
            jOdMie += exp(-jH / shMie) * jStep;
            jTime += jStep;
        }
        vec3 attn = exp(-(kMie * (iOdMie + jOdMie) + kRlh * (iOdRlh + jOdRlh)));
        totalRlh += odR * attn;
        totalMie += odM * attn;
        iTime += iStep;
    }
    return iSun * (pRlh * kRlh * totalRlh + pMie * kMie * totalMie);
}

// Full sky radiance for a direction: day atmosphere + moonlit night + overcast/storm greying.
vec3 skyRadiance(vec3 dir, vec3 sunDir, vec3 moonDir, float cloudCover) {
    vec3 d = dir;
    float below = 0.0;
    if (d.y < 0.0) {  // below the horizon: reuse the horizon colour, darkened (sea/ground haze)
        below = saturate(-d.y * 4.0);
        d.y = 0.0;
        d = normalize(d + vec3(0, 0.001, 0));
    }
    vec3 c = atmosphere(d, sunDir, 22.0);
    c += atmosphere(d, moonDir, 0.35) * vec3(0.55, 0.65, 1.0);
    c += vec3(0.0006, 0.0009, 0.0018);  // airglow so nights are not pure black
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    vec3 grey = vec3(lum) * vec3(0.85, 0.9, 1.0);
    c = mix(c, grey * 0.8, cloudCover * 0.85);
    c *= mix(1.0, 0.35, below);
    return c;
}
