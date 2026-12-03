#version 450
/* Rendu HDR lineaire des supernovas (flash + coquille filamentaire Halpha/[O III]) et nurseries (protoetoiles/O-B + bulle HII). */
layout(location = 0) in vec4 vMeta;    /* x: kind ; y: age/teff/phase ; z: seed ; w: flux ou intensite */
layout(location = 1) in float vShell;
layout(push_constant) uniform Pc { mat4 viewProj; vec4 cam; vec4 par; } pc;
/* pc.par.w : fondu distance camera des bulles HII de nurseries (1 pres < 3000 al -> 0 loin > 8000 al) */
layout(location = 0) out vec4 o;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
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
        p = mat2(1.6, -1.2, 1.2, 1.6) * p;
        amp *= 0.5;
    }
    return s;
}

/* Couleur corps noir linearisee (CIE approximation + pow 2.2) */
vec3 blackbodyLinear(float T) {
    float t = clamp(T, 1500.0, 40000.0) / 100.0;
    float r = t <= 66.0 ? 1.0 : clamp(1.2929 * pow(t - 60.0, -0.1332), 0.0, 1.0);
    float g = t <= 66.0 ? clamp(0.3901 * log(t) - 0.6318, 0.0, 1.0) : clamp(1.1298 * pow(t - 60.0, -0.0755), 0.0, 1.0);
    float b = t >= 66.0 ? 1.0 : (t <= 19.0 ? 0.0 : clamp(0.5432 * log(t - 10.0) - 1.1962, 0.0, 1.0));
    return pow(max(vec3(r, g, b), vec3(0.0)), vec3(2.2));
}

void main() {
    vec2 q = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(q, q);
    if (r2 > 1.0) discard;
    float r = sqrt(r2);
    float kind = vMeta.x;
    float seed = vMeta.z;

    if (kind < 1.5) {
        if (vShell < 0.5) {
            /* Flash supernova : coeur bleu-blanc tres lumineux + subtil halo de diffraction en croix */
            float core = exp(-14.0 * r2);
            float halo = 0.18 * exp(-3.5 * r2);
            float spike = 0.14 * (exp(-28.0 * q.x * q.x - 2.5 * q.y * q.y) + exp(-28.0 * q.y * q.y - 2.5 * q.x * q.x));
            vec3 tint = (kind > 0.5) ? vec3(0.76, 0.88, 1.00) : vec3(0.95, 0.94, 1.00);
            float prof = (core + halo + spike) * (1.0 - r2);
            o = vec4(tint * vMeta.w * 0.08 * prof, 1.0);
            return;
        }
        /* Remanent Sedov-Taylor : coquille en limb-brightening + filaments Halpha et [O III] */
        float ang = atan(q.y, q.x);
        vec2 nCoord = q * 3.4 + vec2(seed * 0.13, seed * 0.29);
        float fil = fbm3(nCoord + vec2(cos(ang * 3.0), sin(ang * 3.0)) * 0.35);
        /* Bord eclairci (coquille mince et filamentaire vue en projection) */
        float limb = exp(-pow((r - 0.86) / 0.085, 2.0)) * 1.10 + 0.16 * exp(-pow((r - 0.62) / 0.20, 2.0));
        float asym = 0.60 + 0.72 * fil;
        vec3 colHa = vec3(0.84, 0.24, 0.36);     /* H-alpha lineaire adouci (naturel) */
        vec3 colO3 = vec3(0.14, 0.78, 0.72);     /* [O III] 501 nm lineaire */
        vec3 colIa = vec3(0.92, 0.56, 0.28);     /* choc riche en Fe/Si pour Type Ia */
        float mixO3 = smoothstep(0.32, 0.72, fil);
        vec3 baseCol = (kind > 0.5) ? mix(colHa, colIa, 0.45 + 0.35 * mixO3)
                                    : mix(colHa, colO3, 0.38 + 0.52 * mixO3);
        vec3 rgb = baseCol * limb * asym * (1.0 - smoothstep(0.93, 1.0, r));
        /* Discret pulsar / residu compact central pour les SN a effondrement de coeur */
        if (kind < 0.5) {
            float pulsar = exp(-180.0 * r2) * 0.40;
            rgb += vec3(0.55, 0.80, 1.00) * pulsar;
        }
        o = vec4(rgb * vMeta.w * 0.34, 1.0);
        return;
    }

    if (kind < 2.5) {
        /* Protoetoile enfouie (rouge-ambre) ou jeune etoile O/B (bleue-blanche) */
        float g = exp(-6.5 * r2) * (1.0 - r2);
        vec3 c = blackbodyLinear(vMeta.y);
        o = vec4(c * vMeta.w * g * 2.2, 1.0);
        return;
    }

    /* Bulle HII (sphere de Stromgren en expansion autour des jeunes O/B) :
       disparait totalement au-dela de 3 000-8 000 al (pc.par.w -> 0) pour zero tache rose a l'echelle galactique */
    if (pc.par.w <= 0.001) discard;
    float phase = vMeta.y;   /* 0 = debut HII, 1 = dispersion */
    float n = fbm3(q * 2.8 + vec2(seed * 0.17, seed * 0.31));
    float cavity = smoothstep(0.15, 0.65, phase);
    float ring = mix(exp(-2.8 * r2), exp(-pow((r - 0.72) / 0.22, 2.0)), cavity);
    float mask = ring * (0.45 + 0.75 * n) * (1.0 - r2);
    vec3 colHii = mix(vec3(0.72, 0.28, 0.38), vec3(0.32, 0.52, 0.78), 0.24 * n);
    o = vec4(colHii * vMeta.w * mask * 0.16 * pc.par.w, 1.0);
}
