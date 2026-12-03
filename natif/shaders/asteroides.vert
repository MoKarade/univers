#version 450
/* Astéroïdes et comètes : chacun avance sur son orbite mesurée (éléments du JPL), calculée ici par l'équation de
   Kepler (ellipse e < 1, parabole e ≈ 1 par Barker, hyperbole e > 1 pour les comètes ouvertes et objets interstellaires).
   Unité : UA. Éclat physique (audit A6) : m = H + 5 log10(r Δ) sous la pose des étoiles ; H >= 90 = magnitude inconnue.
   Mode « Ceintures repères » (pc.par.w > 0, repère amplifié, basculable vers lumière réelle pure dans l'interface) :
   ajoute un repère calibré par population (ceinture principale, Troyens, Centaures, ceinture de Kuiper, disque épars,
   comètes et objets interstellaires) sans neige autour de la Terre, en un seul appel de dessin. */
layout(location = 0) in float inPx;
layout(location = 1) in float inPy;
layout(location = 2) in float inPz;
layout(location = 3) in float inQx;
layout(location = 4) in float inQy;
layout(location = 5) in float inQz;
layout(location = 6) in float inE;
layout(location = 7) in float inM0;
layout(location = 8) in float inN;
layout(location = 9) in float inH;
/* camHi.w : rang de la première comète (0 : non renseigné) ; camLo.w : distance de vue en UA ;
   par : (pose étoiles × fondu temps, hauteur px, jours TDB depuis époque, gain Ceintures repères = fondu/autoPose ou 0). */
layout(push_constant) uniform Pc { mat4 viewProj; vec4 camHi; vec4 camLo; vec4 par; } pc;
layout(location = 0) out vec3 vCol;
void main() {
    vec3 P = vec3(inPx, inPy, inPz);
    vec3 Q = vec3(inQx, inQy, inQz);
    vec3 pos;
    if (inE < 1.0) {
        float M = mod(inM0 + inN * pc.par.z, 6.2831853);
        float E = M + inE * sin(M) * (1.0 + inE * cos(M));
        for (int k = 0; k < 8; k++) E -= (E - inE * sin(E) - M) / max(1.0 - inE * cos(E), 1e-4);
        pos = P * (cos(E) - inE) + Q * sin(E);
    } else if (inE < 1.0001) {
        /* Orbite parabolique (Barker, forme exacte de Cardan : D + D³/3 = M ; P = q p̂, Q = 2q q̂). */
        float M = inM0 + inN * pc.par.z;
        float W = 1.5 * M;
        float U = abs(W) + sqrt(W * W + 1.0);
        float Y = pow(max(U, 1.0), 1.0 / 3.0);
        float D = (W >= 0.0 ? 1.0 : -1.0) * (Y - 1.0 / Y);
        pos = P * (1.0 - D * D) + Q * D;
    } else {
        /* Orbite hyperbolique (e > 1 : e sinh H - H = M ; P = |a| p̂, Q = |a|√(e²-1) q̂). */
        float M = inM0 + inN * pc.par.z;
        float H = clamp(asinh(M / inE), -18.0, 18.0);
        for (int k = 0; k < 8; k++) {
            float sH = sinh(H), cH = cosh(H);
            H = clamp(H - (inE * sH - H - M) / max(inE * cH - 1.0, 1e-4), -18.0, 18.0);
        }
        float halfS = sinh(0.5 * H);
        pos = P * ((inE - 1.0) - 2.0 * halfS * halfS) + Q * sinh(H);
    }
    vec3 p = (pos - pc.camHi.xyz) - pc.camLo.xyz;
    float r = max(length(pos), 1e-6), delta = max(length(p), 1e-9);
    bool isComet = (pc.camHi.w > 0.5 && float(gl_VertexIndex) >= pc.camHi.w) || (inE >= 1.0);
    float fluxReal = 0.0;
    if (inH < 90.0) {
        float m;
        if (isComet) {
            /* Comètes actives : loi photométrique standard JPL SBDB m = M1 + 5 log10(Δ) + 10 log10(r) (K1 = 2,5 n ≈ 10). */
            m = inH + (5.0 * log(delta) + 10.0 * log(r)) / log(10.0);
        } else {
            /* Astéroïdes : fonction de phase UAI H-G (Bowell et al. 1989, G = 0,15) au lieu d'ignorer l'angle de phase α. */
            float cosA = clamp(dot(pos, p) / (r * delta), -1.0, 1.0);
            float alpha = acos(cosA);
            float tanHalf = tan(0.5 * min(alpha, 3.05));
            float phi1 = exp(-3.33 * pow(max(tanHalf, 0.0), 0.63));
            float phi2 = exp(-1.87 * pow(max(tanHalf, 0.0), 1.22));
            float phaseHG = max(0.85 * phi1 + 0.15 * phi2, 1e-4);
            m = inH + (5.0 * log(r * delta) - 2.5 * log(phaseHG)) / log(10.0);
        }
        fluxReal = pc.par.x * pow(10.0, -0.4 * m);
    }
    float baseSize = 1.5;
    vec3 colGuide = vec3(0.0);
    if (pc.par.w > 0.0) {
        float viewDistAu = max(pc.camLo.w, 0.0);
        float viewFade = smoothstep(0.3, 3.0, viewDistAu) * (1.0 - smoothstep(2000.0, 8000.0, viewDistAu));
        float gFade = pc.par.w * viewFade * smoothstep(0.05, 0.8, delta);
        if (gFade > 0.0) {
            float a = length(P);
            float guidePeak = 0.0;
            vec3 guideTint = vec3(0.92, 0.79, 0.62);
            if (inE >= 1.0) {
                float farCut = 1.0 / (1.0 + (r / 250.0) * (r / 250.0));
                guidePeak = 0.09 * farCut;
                guideTint = vec3(0.55, 0.95, 1.0);
                baseSize = 2.2;
            } else if (isComet) {
                float hEff = inH < 50.0 ? inH : 14.0;
                float wH = clamp(exp2(-0.18 * (hEff - 12.0)), 0.25, 2.5);
                float farCut = 1.0 / (1.0 + (r / 300.0) * (r / 300.0));
                guidePeak = 0.028 * wH * farCut;
                guideTint = vec3(0.70, 0.90, 1.0);
                baseSize = 1.8;
            } else if (a >= 55.0) {
                float wH = inH < 50.0 ? clamp(exp2(-0.28 * (inH - 7.5)), 0.30, 3.5) : 0.5;
                float distScale = clamp(180.0 / max(viewDistAu, 180.0), 0.25, 1.0);
                guidePeak = 0.036 * wH * distScale;
                guideTint = vec3(0.48, 0.65, 1.0);
                baseSize = 2.0;
            } else if (a >= 29.5) {
                float wH = inH < 50.0 ? clamp(exp2(-0.28 * (inH - 7.5)), 0.30, 3.5) : 0.5;
                float distScale = clamp(150.0 / max(viewDistAu, 150.0), 0.25, 1.0);
                guidePeak = 0.044 * wH * distScale;
                guideTint = vec3(0.55, 0.80, 1.0);
                baseSize = 2.0;
            } else if (a >= 5.6) {
                float wH = inH < 50.0 ? clamp(exp2(-0.20 * (inH - 14.5)), 0.35, 3.0) : 0.5;
                guidePeak = 0.034 * wH;
                guideTint = vec3(0.68, 0.78, 0.90);
                baseSize = 1.8;
            } else if (a >= 4.7) {
                float wH = inH < 50.0 ? clamp(exp2(-0.25 * (inH - 14.6)), 0.20, 3.0) : 0.4;
                float crowd = 1.0 / (1.0 + (viewDistAu / 45.0) * (viewDistAu / 45.0));
                guidePeak = 0.0085 * wH * crowd;
                guideTint = vec3(0.95, 0.80, 0.48);
            } else if (a >= 1.85) {
                float wH = inH < 50.0 ? clamp(exp2(-0.35 * (inH - 17.5)), 0.10, 4.0) : 0.2;
                float crowd = 1.0 / (1.0 + (viewDistAu / 28.0) * (viewDistAu / 28.0));
                guidePeak = 0.00045 * wH * crowd;
                guideTint = vec3(0.92, 0.79, 0.62);
            }
            colGuide = guideTint * (guidePeak * gFade);
        }
    }
    float size = clamp(baseSize + 1.2 * log2(1.0 + fluxReal), baseSize, 14.0) * pc.par.y / 1080.0;
    vec3 colReal = vec3(0.61, 0.53, 0.43) / 0.61 * min(fluxReal, 3.0e4) / (size * size);   /* teinte de la page, en lumière linéaire ; même énergie quelle que soit la taille */
    vCol = colReal + colGuide;
    gl_Position = pc.viewProj * vec4(p, 1.0);
    gl_PointSize = size;
}
