#version 450
/* Nébuleuses 3D en espace HDR linéaire (nebuleuses.h) :
   - par.w == 1 : nébuleuse planétaire (Chornay & Walton 2021) : anneau [O III] bleu-vert au centre, Halpha rose-rouge au bord.
   - par.w == 2 : nuage moléculaire mesuré (Zucker et al. 2020 : Orion, Carène, Aigle, Taureau…) rendu en nébuleuse
     d'émission/réflexion filamenteuse (fBm 3 octaves : lueur Halpha + réflexion bleue autour des étoiles jeunes +
     modulation douce de poussière, en mélange additif afin de ne jamais noircir les étoiles situées devant). */
layout(location = 0) in float vPart;
layout(push_constant) uniform Pc { mat4 viewProj; vec4 cam; vec4 par; } pc;
layout(location = 0) out vec4 o;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.53);
    return fract(p.x * p.y);
}

float noise2(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm3(vec2 p) {
    float s = 0.0, amp = 0.55;
    for (int i = 0; i < 3; ++i) {
        s += amp * noise2(p);
        p = mat2(1.65, -1.15, 1.15, 1.65) * p;
        amp *= 0.5;
    }
    return s;
}

void main() {
    vec2 q = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(q, q);
    if (r2 > 1.0) discard;
    float r = sqrt(r2);

    if (pc.par.w < 1.5) {
        /* Nébuleuse planétaire : coquille [O III] (501 nm) et Halpha (656 nm) en lumière linéaire */
        float n = fbm3(q * 3.0 + vec2(1.7, 4.3));
        float shell = (0.45 + 0.55 * exp(-pow((r - 0.62) / 0.24, 2.0))) * exp(-2.2 * r2) * (1.0 - r2);
        vec3 colO3 = vec3(0.06, 0.78, 0.68);
        vec3 colHa = vec3(0.95, 0.14, 0.28);
        vec3 c = mix(colO3, colHa, smoothstep(0.28, 0.85, r));
        o = vec4(c * 0.55 * shell * (0.75 + 0.5 * n) * vPart, 1.0);
    } else {
        /* Nuage moléculaire mesuré (Zucker 2020 : Coalsack, Chamaeleon, Taurus, Perseus, Orion…) :
           voile poussiéreux/réflexion naturel et discret (pas de boules roses fluo). */
        vec2 p = q * 2.6;
        float f1 = fbm3(p + vec2(2.3, 5.1));
        float f2 = fbm3(p * 1.9 + vec2(f1 * 1.3, -f1 * 0.9) + vec2(7.1, 1.4));
        float ridge = 1.0 - abs(2.0 * f2 - 1.0);
        float filaments = pow(clamp(ridge, 0.0, 1.0), 1.6) * (0.55 + 0.45 * f1);
        /* Modulation douce par les veines de poussière (en additif, sans noircir les étoiles devant) */
        float dustMod = 0.28 + 0.72 * smoothstep(0.22, 0.78, f1);
        float env = exp(-2.4 * r2) * (1.0 - r2);
        vec3 colRefl = vec3(0.26, 0.38, 0.58);   /* réflexion bleu-gris très douce */
        vec3 colDust = vec3(0.38, 0.31, 0.25);   /* poussière froide/tiède naturelle */
        vec3 colCore = vec3(0.46, 0.32, 0.28);   /* soupçon subtil de lueur chaude au cœur des filaments */
        vec3 tint = mix(colDust, colRefl, smoothstep(0.38, 0.80, f2) * (1.0 - 0.45 * r));
        tint = mix(tint, colCore, smoothstep(0.55, 0.92, filaments) * 0.35);
        o = vec4(tint * (0.03 + 0.09 * filaments) * dustMod * env * vPart, 1.0);
    }
}
