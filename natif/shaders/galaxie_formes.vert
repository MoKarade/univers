#version 450
/* Galaxies de forme MESURÉE (galaxies_formes.h : 532 427 galaxies SGA-2020 / HyperLEDA / Cosmicflows-4).
   Qualité & dynamique niveau Voie lactée (modèle astrophysique contraint par D26, b/a, PA, T, r, g-r) :
   - Couleurs CIE 1931 linéaires (zéro double gamma) ;
   - Rayon physique exact via distance angulaire d_A = d0 / (1 + z), invariant avec a(t) ;
   - Rotation différentielle temps réel (courbe plate Tully-Fisher v(r) = v_flat * tanh(r / (0.6 h_d)), barre en bloc,
     mouvement orbital lent Faber-Jackson pour les elliptiques) ;
   - Barre centrale (~65 % des spirales), bras spiraux floconneux + éperons (spurs), 4 % régions HII roses Hα en grappes,
     bandes de poussière / rougissement Cardelli sur le plan médian et le bord interne des bras ;
   - 1 à 3 particules réservées sur les galaxies zoomées pour les supernovas extragalactiques (taux ∝ L_r / L_MW). */
struct Rec { float ux, uy, uz, z, d, diam, ba, pa, T, r, gr; uint f; };
layout(std430, set = 0, binding = 0) readonly buffer Recs { Rec rec[]; };
layout(std430, set = 0, binding = 1) readonly buffer Pos { vec4 rel[]; };      /* xyz : rel. caméra (al) ; w : d0 (comobile à t=0, al) */
layout(std430, set = 0, binding = 2) readonly buffer Nb { uint npart[]; };      /* particules de la galaxie à cette image */
layout(push_constant) uniform Pc { mat4 viewProj; vec4 par; vec4 par2; vec4 par3; } pc;
/* par : exposition, hauteur (px), pixels/rad, mode (0 point, 1 particules) ;
   par2 : vieillissement (lumière disque, bulbe, température disque, bulbe) ;
   par3 : x = timeGa (Ga depuis J2000). */
layout(location = 0) out vec3 vCol;
const float LY_PER_PC = 3.2615638;
const float KPC_LY = 3261.5637769;
const float EPS = 0.40909280;      /* obliquité J2000 (rad) */
const float KM_S_GA_TO_KPC = 1.0227122;      /* 1 km/s pendant 1 Ga = 1,0227 kpc */

uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float U(uint x) { return (float(h(x)) + 0.5) / 4294967296.0; }
float N01(uint x) { return sqrt(-2.0 * log(max(U(x), 1e-7))) * cos(6.2831853 * U(x ^ 0x9e3779b9u)); }

/* Couleur d'un corps noir en sRGB LINÉAIRE (linéarisation pow(..., 2.2) de Tanner Helland -> fin du double gamma). */
vec3 couleurT(float T) {
    float t = clamp(T, 1800.0, 40000.0) / 100.0;
    float r = t <= 66.0 ? 1.0 : clamp(1.2929 * pow(t - 60.0, -0.1332), 0.0, 1.0);
    float g = t <= 66.0 ? clamp(0.3901 * log(t) - 0.6318, 0.0, 1.0) : clamp(1.1298 * pow(t - 60.0, -0.0755), 0.0, 1.0);
    float b = t >= 66.0 ? 1.0 : (t <= 19.0 ? 0.0 : clamp(0.5432 * log(t - 10.0) - 1.1962, 0.0, 1.0));
    vec3 lin = pow(max(vec3(r, g, b), vec3(0.0)), vec3(2.2));
    return lin / max(max(lin.r, lin.g), max(lin.b, 1e-4));
}
/* g - r -> B - V (borné [-0,4 ; 2,5]) -> température (Ballesteros 2012) */
float tempGR(float gr) {
    float bv = clamp(0.98 * gr + 0.22, -0.4, 2.5);
    return 4600.0 * (1.0 / (0.92 * bv + 1.7) + 1.0 / (0.92 * bv + 0.62));
}

void cacher() { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); gl_PointSize = 0.0; vCol = vec3(0.0); }

void main() {
    bool particules = pc.par.w > 0.5;
    uint g = particules ? uint(gl_InstanceIndex) : uint(gl_VertexIndex);
    uint k = particules ? uint(gl_VertexIndex) : 0u;
    Rec R = rec[g];
    vec4 P = rel[g];
    if (P.w <= 0.0) { cacher(); return; }
    float dCam = max(length(P.xyz), 1.0);
    float diamRad = R.diam * 2.9088821e-4;
    float dA = P.w / (1.0 + max(R.z, 0.0));      /* distance angulaire exacte, invariante avec a(t) */
    float sizeLy = diamRad * dA;
    float px = sizeLy / dCam * pc.par.z;
    float s = smoothstep(2.0, 8.0, px);
    float F = pc.par.x * pow(10.0, -0.4 * R.r);      /* flux vu du Soleil à t = 0 */
    uint seed = g * 2654435761u;

    /* Type morphologique T de Vaucouleurs : mesuré, sinon tiré [modèle] */
    float T = R.T;
    if (T > 90.0) { float u = U(seed ^ 77u); T = u < 0.2 ? -5.0 : (u < 0.3 ? -2.0 : (u < 0.9 ? 1.0 + 7.0 * U(seed ^ 78u) : 10.0)); }
    float Tc = R.gr < 90.0 ? tempGR(R.gr) : (T < -1.0 ? 4300.0 : (T < 6.0 ? 5200.0 : 7500.0));

    bool vieille = T < -1.0;
    vec3 p = P.xyz, col = couleurT(Tc * (vieille ? pc.par2.w : pc.par2.z));
    F *= vieille ? pc.par2.y : pc.par2.x;
    float part = 1.0 - s;
    if (!particules && npart[g] == 0u) part = 1.0;
    float timeGa = pc.par3.x;
    bool isSnFlash = false;
    float snMagApp = 99.0;

    if (particules) {
        uint n = max(npart[g], 1u);
        if (k >= n) { cacher(); return; }
        part = s / float(n);

        /* Repère du ciel autour de la galaxie (écliptique J2000 : PNC = (0, +sin(eps), +cos(eps))) */
        vec3 u = vec3(R.ux, R.uy, R.uz);
        vec3 ncp = vec3(0.0, sin(EPS), cos(EPS));
        vec3 est = normalize(cross(ncp, u)), nord = cross(u, est);
        float pa = radians(R.pa >= 0.0 ? R.pa : 360.0 * U(seed ^ 11u));
        float ba = R.ba > 0.0 ? clamp(R.ba, 0.05, 1.0) : 0.3 + 0.7 * U(seed ^ 12u);
        float q0 = 0.2, cosi = sqrt(clamp((ba * ba - q0 * q0) / (1.0 - q0 * q0), 0.0, 1.0)), sini = sqrt(1.0 - cosi * cosi);
        vec3 grand = cos(pa) * nord + sin(pa) * est, petit = -sin(pa) * nord + cos(pa) * est;
        float proche = U(seed ^ 13u) < 0.5 ? 1.0 : -1.0;
        vec3 incl = cosi * petit + proche * sini * u;
        vec3 nrm = normalize(cross(grand, incl));
        vec3 e1 = grand, e2 = normalize(cross(nrm, e1));

        float R26 = 0.5 * sizeLy;             /* rayon physique à l'isophote 26 (al) */
        float hd = max(R26 / 3.5, 100.0);     /* longueur d'échelle du disque (al) */
        float sens = U(seed ^ 19u) < 0.5 ? 1.0 : -1.0;

        /* Magnitude absolue M_r à t = 0 -> vitesse plate Tully-Fisher (McGaugh et al. 2000 / Pizagno et al. 2007)
           log10(v_flat / 200) ≈ -0,13 * (M_r + 21,0) -> bornée [55, 360] km/s */
        float dLum0 = max(P.w * (1.0 + max(R.z, 0.0)), 1.0);
        float Mr = R.r - 5.0 * log(dLum0 / (10.0 * LY_PER_PC)) / log(10.0);
        float vFlat = clamp(200.0 * pow(10.0, -0.13 * (Mr + 21.0)), 55.0, 360.0);
        float lRatioMw = clamp(pow(10.0, -0.4 * (Mr - (-21.0))), 0.01, 20.0);

        /* 1 à 3 particules réservées pour les supernovas extragalactiques sur les galaxies zoomées (n >= 2000) */
        uint nSn = n >= 12000u ? 3u : (n >= 2000u ? 1u : 0u);
        if (k < nSn && abs(timeGa) > 1.0e-10) {
            /* Taux ~1,63 SN/siècle × L/L_MW : fenêtre active de ~1,5 an visible comme flash bleu-blanc */
            float ratePerGa = max(1.63e7 * lRatioMw, 1.0e5);
            float cycle = timeGa * ratePerGa / float(nSn) + float(k) * 0.371 + U(seed ^ (k * 97u + 3u));
            float slotId = floor(cycle);
            float phase = fract(cycle);      /* 0..1 entre deux SN de cette fente */
            float snAgeYr = phase * (1.0e9 * float(nSn) / ratePerGa);
            if (snAgeYr >= 0.0 && snAgeYr < 1.2) {
                uint sq = seed ^ (uint(abs(slotId) * 1664525.0) + k * 747796405u);
                float sr = hd * (0.4 + 1.8 * sqrt(U(sq ^ 1u)));
                float sph = 6.2831853 * U(sq ^ 2u);
                vec3 so = sr * (cos(sph) * e1 + sin(sph) * e2) + 0.05 * hd * N01(sq ^ 3u) * nrm;
                p += so;
                float mPeak = U(sq ^ 4u) < 0.25 ? -19.3 : -17.5;      /* 25 % Type Ia, 75 % effondrement de cœur */
                float fadeMag = snAgeYr < 0.05 ? 0.0 : (snAgeYr < 0.35 ? 1.5 * (snAgeYr - 0.05) / 0.30 : 1.5 + 4.5 * (snAgeYr - 0.35));
                float dSn = max(length(p), 1.0);
                snMagApp = mPeak + fadeMag + 5.0 * log(dSn / (10.0 * LY_PER_PC)) / log(10.0);
                col = couleurT(mix(18000.0, 5500.0, clamp(snAgeYr / 0.8, 0.0, 1.0)));
                isSnFlash = true;
            } else {
                cacher();
                return;
            }
        }

        if (!isSnFlash) {
            uint q = seed ^ (k * 0x85ebca6bu + 0x27d4eb2fu);
            vec3 o;
            float tcomp = Tc;
            bool isHii = false;
            float dustAv = 0.0;

            if (T < -2.5) {
                /* Elliptique : profil de Hernquist + mouvement orbital lent Faber-Jackson (dispersion σ ~ 0,7 vFlat) */
                float v = U(q), a = 0.25 * R26;
                float rr = min(a * sqrt(v) / max(1.0 - sqrt(v), 1e-4), 3.0 * R26);
                float cz = 2.0 * U(q ^ 1u) - 1.0, ph = 6.2831853 * U(q ^ 2u);
                float orbDir = U(q ^ 21u) < 0.5 ? 1.0 : -1.0;
                float dPhi = orbDir * (0.45 * vFlat * KM_S_GA_TO_KPC * timeGa) / max(rr / KPC_LY, 0.3);
                ph += dPhi;
                float st = sqrt(max(1.0 - cz * cz, 0.0));
                vec3 d = vec3(st * cos(ph), st * sin(ph), cz);
                o = rr * (d.x * grand + ba * d.y * petit + ba * d.z * u);
                tcomp = Tc - 300.0;
            } else {
                float bt = T < 0.5 ? 0.45 : clamp(0.42 - 0.045 * T, 0.03, 0.42);
                bool hasBar = (T >= 0.0 && T <= 7.0) && (U(seed ^ 23u) < 0.65);
                float barFrac = hasBar ? clamp(0.16 - 0.012 * T, 0.06, 0.16) : 0.0;
                float barPhi0 = 6.2831853 * U(seed ^ 24u);
                /* Vitesse angulaire de la barre en bloc : Ω_p ≈ vFlat / (1,6 h_d) */
                float barOmega = sens * (vFlat * KM_S_GA_TO_KPC) / max(1.6 * hd / KPC_LY, 0.5);
                float barPhi = barPhi0 + barOmega * timeGa;
                float uComp = U(q ^ 3u);

                if (uComp < bt) {
                    /* Bulbe central (Hernquist aplati, rotation douce) */
                    float v = U(q ^ 4u), a = 0.08 * R26;
                    float rr = min(a * sqrt(v) / max(1.0 - sqrt(v), 1e-4), R26);
                    float cz = 2.0 * U(q ^ 5u) - 1.0, ph = 6.2831853 * U(q ^ 6u);
                    float vRot = 0.4 * vFlat * tanh(rr / max(0.35 * hd, 100.0));
                    ph += sens * (vRot * KM_S_GA_TO_KPC * timeGa) / max(rr / KPC_LY, 0.25);
                    float st = sqrt(max(1.0 - cz * cz, 0.0));
                    o = rr * (st * cos(ph) * e1 + st * sin(ph) * e2 + 0.68 * cz * nrm);
                    tcomp = Tc - 650.0;
                    F *= pc.par2.y / (vieille ? pc.par2.y : pc.par2.x);
                } else if (uComp < bt + barFrac) {
                    /* Barre stellaire centrale tournant en bloc à Ω_p */
                    float bx = (2.0 * U(q ^ 25u) - 1.0) * 1.15 * hd;
                    float by = 0.22 * hd * N01(q ^ 26u);
                    float bz = 0.12 * hd * N01(q ^ 27u);
                    float cb = cos(barPhi), sb = sin(barPhi);
                    vec2 rotB = vec2(bx * cb - by * sb, bx * sb + by * cb);
                    o = rotB.x * e1 + rotB.y * e2 + bz * nrm;
                    tcomp = Tc - 450.0;
                } else if (T > 9.5) {
                    /* Galaxie irrégulière : grumeaux d'étoiles jeunes + régions HII */
                    uint c = h(q ^ 7u) % 9u;
                    float cr = hd * 1.5 * sqrt(U(seed ^ (c * 31u + 1u))), cph = 6.2831853 * U(seed ^ (c * 31u + 2u));
                    float vRot = 0.6 * vFlat * tanh(cr / max(0.8 * hd, 100.0));
                    cph += sens * (vRot * KM_S_GA_TO_KPC * timeGa) / max(cr / KPC_LY, 0.4);
                    vec2 cc = cr * vec2(cos(cph), sin(cph)) + 0.35 * hd * vec2(N01(q ^ 8u), N01(q ^ 9u));
                    o = cc.x * e1 + cc.y * e2 + 0.15 * hd * N01(q ^ 10u) * nrm;
                    tcomp = Tc + 2600.0;
                    isHii = U(q ^ 28u) < 0.06;
                } else {
                    /* Disque exponentiel + bras spiraux floconneux + éperons (spurs) + HII + bandes de poussière */
                    float rr = -hd * log(max(U(q ^ 11u) * U(q ^ 12u), 1e-6));
                    float ph = 6.2831853 * U(q ^ 13u);
                    float zOff = 0.075 * hd * N01(q ^ 19u);
                    float armShare = T > 0.5 ? (T < 5.5 ? 0.58 : 0.38) : 0.0;
                    float uArm = U(q ^ 14u);
                    float armProximity = 0.0;
                    if (uArm < armShare) {
                        float arms = T < 5.5 ? (U(seed ^ 29u) < 0.7 ? 2.0 : 4.0) : 3.0 + floor(3.0 * U(seed ^ 15u));
                        float pitch = radians(clamp(8.5 + 2.8 * T, 8.0, 32.0));
                        float j = floor(arms * U(q ^ 16u));
                        float lnR = log(max(rr, 0.08 * hd) / hd);
                        /* Modulation multi-fréquence : casse la géométrie « tracée au compas » (bras irréguliers & grumeaux) */
                        float wobble = 0.22 * sin(lnR * 3.1 + j * 2.1 + 6.28 * U(seed ^ 31u))
                                     + 0.14 * cos(lnR * 6.7 - j * 1.3 + 6.28 * U(seed ^ 32u));
                        float basePh = 6.2831853 * (U(seed ^ 17u) + j / arms) - sens * (lnR / tan(pitch) + wobble);
                        /* 28 % des particules de bras forment des éperons (spurs) qui bifurquent vers l'extérieur */
                        bool spur = U(q ^ 33u) < 0.28;
                        float spurShift = spur ? (0.35 + 0.45 * U(q ^ 34u)) * sens * (0.4 + 0.6 * U(q ^ 35u)) : 0.0;
                        float spread = (T < 4.0 ? 0.24 : 0.36) * (0.65 + 0.7 * U(q ^ 36u));
                        float dPhArm = spread * N01(q ^ 18u);
                        ph = basePh + spurShift + dPhArm;
                        zOff *= 0.45;      /* population jeune concentrée dans le plan mince */
                        tcomp = Tc + (spur ? 1900.0 : 2800.0) + 1200.0 * U(q ^ 37u);
                        armProximity = exp(-2.5 * dPhArm * dPhArm);
                        /* 4 % de régions HII roses Hα en grappes sur les bras spiraux */
                        if (U(q ^ 38u) < 0.068) {
                            uint clump = h(seed ^ (uint(j) * 131u + (h(q ^ 39u) % 24u) * 17u));
                            float cR = hd * (0.55 + 2.2 * U(clump ^ 1u));
                            float cLn = log(max(cR, 0.08 * hd) / hd);
                            float cPh = 6.2831853 * (U(seed ^ 17u) + j / arms) - sens * (cLn / tan(pitch));
                            rr = cR + 0.08 * hd * N01(q ^ 40u);
                            ph = cPh + 0.09 * N01(q ^ 41u);
                            zOff = 0.025 * hd * N01(q ^ 42u);
                            isHii = true;
                        }
                        /* Bord interne du bras spiral : bande de poussière plus dense */
                        if (dPhArm * sens < 0.0 && abs(dPhArm) < 0.22) dustAv += 0.95 * exp(-rr / (2.2 * hd));
                    }
                    /* Rotation différentielle temps réel : v(r) = vFlat * tanh(r / (0,6 h_d)) */
                    float vRot = vFlat * tanh(rr / max(0.6 * hd, 100.0));
                    ph += sens * (vRot * KM_S_GA_TO_KPC * timeGa) / max(rr / KPC_LY, 0.35);
                    o = rr * (cos(ph) * e1 + sin(ph) * e2) + zOff * nrm;
                    /* Poussière dans le plan médian (spectaculaire sur les galaxies vues par la tranche, ba petit) */
                    float edgeFactor = (1.0 - cosi) * exp(-abs(zOff) / max(0.04 * hd, 30.0)) * exp(-rr / (2.5 * hd));
                    dustAv += 1.8 * edgeFactor + 0.25 * armProximity * exp(-abs(zOff) / max(0.05 * hd, 30.0));
                }
            }
            p += o;
            if (isHii) {
                col = vec3(1.0, 0.16, 0.34);      /* Hα 656 nm en sRGB linéaire */
                F *= 1.6;                         /* grappes HII légèrement plus brillantes que les étoiles du champ */
            } else {
                col = couleurT(tcomp * (vieille ? pc.par2.w : pc.par2.z));
            }
            if (dustAv > 0.01) {
                col *= pow(vec3(10.0), -0.4 * min(dustAv, 3.5) * vec3(0.75, 1.0, 1.32));
            }
        }
    }

    float d = max(length(p), 1.0);
    float flux = isSnFlash ? pc.par.x * pow(10.0, -0.4 * snMagApp) : F * part * (P.w / d) * (P.w / d);
    float size = isSnFlash ? clamp(2.0 + 1.4 * log2(1.0 + flux), 2.0, 12.0) * pc.par.y / 1080.0
                           : (particules ? 1.6 * pc.par.y / 1080.0 : clamp(1.5 + 1.2 * log2(1.0 + flux), 1.5, 6.0) * pc.par.y / 1080.0);
    if (flux <= 0.0) { cacher(); return; }
    vCol = col * min(flux, 3.0e4) / (size * size);
    gl_Position = pc.viewProj * vec4(p, 1.0);
    gl_PointSize = size;
}
