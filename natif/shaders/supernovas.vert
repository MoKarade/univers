#version 450
/* Supernovas galactiques (kind 0 = effondrement de coeur Type II/Ib/Ic, kind 1 = Type Ia)
   et nurseries stellaires (kind 2 = protoetoile/etoile jeune O-B, kind 3 = bulle HII Stromgren).
   Toutes les couleurs sont produites en espace lineaire CIE dans supernovas.frag. */
layout(location = 0) in vec4 inPR;      /* x, y, z (al, ecliptique J2000), radiusLy (rayon remanent ou bulle HII) */
layout(location = 1) in vec4 inMeta;    /* x: absMagV ; y: age (ans pour SN, Teff K pour kind 2, phase 0..1 pour kind 3) ; z: kind ; w: seed */
layout(push_constant) uniform Pc { mat4 viewProj; vec4 cam; vec4 par; } pc;
/* cam.xyz : camera (al) ; cam.w : fondu global (0..1) ; par : exposition, hauteur px, px/rad, reserve */

layout(location = 0) out vec4 vMeta;    /* x: kind ; y: age/teff/phase ; z: seed ; w: flux ou intensite */
layout(location = 1) out float vShell;  /* 0 = point/flash, 1 = coquille etendue (remanent ou bulle HII) */

const float LY_PER_PC = 3.2615638;

void hide() {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    gl_PointSize = 0.0;
    vMeta = vec4(0.0);
    vShell = 0.0;
}

void main() {
    vec3 p = inPR.xyz - pc.cam.xyz;
    float d = max(length(p), 1e-3);
    float kind = inMeta.z;
    float heightScale = pc.par.y / 1080.0;

    if (kind < 1.5) {
        /* Supernova : flash (< 2 ans) ou remanent Sedov-Taylor (2..30000 ans) */
        float age = inMeta.y;
        float mApp = inMeta.x + 5.0 * log(d / LY_PER_PC) / log(10.0) - 5.0;
        float flux = (inMeta.x < 50.0) ? pc.par.x * pow(10.0, -0.4 * mApp) : 0.0;
        if (age < 2.0) {
            if (flux <= 1e-6) { hide(); return; }
            float sz = clamp(2.8 + 1.8 * log2(1.0 + flux), 2.8, 56.0) * heightScale;
            gl_Position = pc.viewProj * vec4(p, 1.0);
            gl_PointSize = sz;
            vMeta = vec4(kind, age, inMeta.w, min(flux, 5.0e4) * pc.cam.w);
            vShell = 0.0;
        } else {
            float rLy = max(inPR.w, 0.05);
            float remPx = (rLy / d) * pc.par.z;
            if (remPx < 0.6 || d < rLy * 0.4) { hide(); return; }
            /* Luminosite de la coquille : decroit doucement sur 30 ka (phase radiative Cioffi 1988) */
            float ageFrac = clamp((age - 2.0) / 30000.0, 0.0, 1.0);
            float fadeAge = (1.0 - smoothstep(0.65, 1.0, ageFrac)) * smoothstep(0.0, 0.002, ageFrac + 0.001);
            float sz = clamp(2.2 * remPx, 3.0, 768.0);
            float shellLum = (0.35 + 0.65 * (1.0 - ageFrac)) * fadeAge * pc.cam.w * smoothstep(0.6, 2.5, remPx);
            gl_Position = pc.viewProj * vec4(p, 1.0);
            gl_PointSize = sz;
            vMeta = vec4(kind, ageFrac, inMeta.w, shellLum);
            vShell = 1.0;
        }
    } else if (kind < 2.5) {
        /* Nurserie : protoetoile enfouie ou jeune etoile O/B */
        float mApp = inMeta.x + 5.0 * log(d / LY_PER_PC) / log(10.0) - 5.0;
        float flux = pc.par.x * pow(10.0, -0.4 * mApp) * pc.cam.w;
        if (flux <= 1e-6) { hide(); return; }
        float sz = clamp(1.8 + 1.3 * log2(1.0 + flux), 1.8, 18.0) * heightScale;
        gl_Position = pc.viewProj * vec4(p, 1.0);
        gl_PointSize = sz;
        vMeta = vec4(kind, inMeta.y, inMeta.w, min(flux, 3.0e4) / max(sz * sz, 1.0));
        vShell = 0.0;
    } else {
        /* Nurserie : bulle HII (sphere de Stromgren en expansion puis dispersion) */
        float rLy = max(inPR.w, 0.2);
        float px = (rLy / d) * pc.par.z;
        if (px < 0.8 || d < rLy * 0.5) { hide(); return; }
        float sz = clamp(2.1 * px, 3.0, 640.0);
        float intens = clamp(inMeta.x, 0.0, 1.0) * pc.cam.w * smoothstep(0.8, 3.0, px) * smoothstep(0.5, 2.2, d / rLy);
        gl_Position = pc.viewProj * vec4(p, 1.0);
        gl_PointSize = sz;
        vMeta = vec4(kind, inMeta.y, inMeta.w, intens);
        vShell = 1.0;
    }
}
