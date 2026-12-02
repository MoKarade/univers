#version 450
/* Déviation de la lumière par la gravité (lentille.h) : Schwarzschild et métrique de Kerr (Bardeen 1973),
   anneau de photons + disque relativiste EHT (effet Doppler + décalage gravitationnel, D < 100 r_s),
   test de profondeur (les astres devant la lentille ne sont pas déviés) et repli ciel complet sans couture.

   Sécurité --validation-gpu : tout accès à Tables.defl[] passe par safeDefl() borné dans [0, totalTableFloats - 1]. */

layout(set = 0, binding = 0) uniform sampler2D scene;
layout(std430, set = 0, binding = 1) readonly buffer Tables { float defl[]; };
layout(set = 0, binding = 3) uniform sampler2D depthTex;      /* mode 1 : distance linéaire (al) ; mode 2 : premier plan HDR */
layout(set = 0, binding = 4) uniform sampler2D skyFallback;   /* panorama équirectangulaire tout-ciel (écliptique J2000) */

struct HoleUbo {
    vec4 eAlpha;   /* xyz : axe +alpha (rétrograde) en repère caméra ; w : spin a* dans [0, 0.998] */
    vec4 eBeta;    /* xyz : axe +beta (spin projeté) en repère caméra ; w : sin(i) */
    vec4 kerr;     /* x : r0 = D / (GM/c²) ; y : cos(i) ; z : rIsco (GM/c²) ; w : offset table b_c(psi) dans defl[] */
    vec4 disk;     /* x : intensité proche (0 si D >= 100 r_s) ; y : 1 = modèle EHT Kerr+Doppler, 0 = anneau Schwarzschild ; z : rOuter ; w : réserve */
};

layout(std140, set = 0, binding = 2) uniform Ubo {
    vec4 camRight;       /* xyz : cam.right (écliptique J2000) ; w : depthMode (0 aucun, 1 distance al, 2 premier plan HDR) */
    vec4 camUp;          /* xyz : cam.up ; w : skyMode (0 continuum galactique analytique, 1 texture skyFallback) */
    vec4 camFwd;         /* xyz : cam.fwd ; w : exposition du repli ciel complet */
    vec4 meta;           /* x : kTable ; y : kKerrTable ; z : totalTableFloats ; w : réserve */
    vec4 lensDist[2];    /* distances D (al) des 6 lentilles au plus */
    HoleUbo hole[2];     /* paramètres Kerr et disque des 2 trous noirs actifs au plus */
} ubo;

struct L { vec4 dir; vec4 par; };   /* dir : direction (caméra) et genre (0 faible, 1+slot trou noir) ; par : (2GM/c²D, angle du disque, début de table, chi max) */
layout(push_constant) uniform Pc { vec4 cam; L lens[6]; } pc;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;

const float PI = 3.14159265358979323846;
const float BC_SCHW = 5.196152422706632;   /* 3√3 */

/* Lecture strictement bornée dans Tables.defl[] (zéro hors borne sous --validation-gpu). */
float safeDefl(int idx) {
    int lim = max(int(ubo.meta.z) - 1, 0);
    return defl[clamp(idx, 0, lim)];
}

float lensDistOf(int k) {
    int v = clamp(k >> 2, 0, 1);
    int c = k & 3;
    return c == 0 ? ubo.lensDist[v].x : (c == 1 ? ubo.lensDist[v].y : (c == 2 ? ubo.lensDist[v].z : ubo.lensDist[v].w));
}

/* Facteur de décalage relativiste g = nu_obs / nu_em (Cunningham 1975 ; Luminet 1979) :
   combine décalage gravitationnel et effet Doppler prograde (cosPsi < 0 => côté approche => g > 1). */
float kerrDoppler(float r, float b, float cosPsi, float aStar, float sinInc) {
    float rSafe = max(r, 1.05);
    float om = 1.0 / (rSafe * sqrt(rSafe) + aStar);
    float num2 = 1.0 - 2.0 / rSafe + 4.0 * aStar * om / rSafe
               - (rSafe * rSafe + aStar * aStar + 2.0 * aStar * aStar / rSafe) * om * om;
    float num = sqrt(max(num2, 1e-4));
    float den = max(1.0 + om * b * cosPsi * sinInc, 0.25);
    return num / den;
}

/* Teinte thermique / synchrotron décalée par g (modèle relativiste EHT : rouge-orangé en éloignement, or-blanc en approche). */
vec3 relativisticTint(float g) {
    float t = clamp((g - 0.45) / 1.15, 0.0, 1.0);
    vec3 red = vec3(1.00, 0.26, 0.06);
    vec3 mid = vec3(1.00, 0.64, 0.22);
    vec3 hot = vec3(1.00, 0.92, 0.78);
    return t < 0.5 ? mix(red, mid, t * 2.0) : mix(mid, hot, (t - 0.5) * 2.0);
}

/* Repli ciel complet (écliptique J2000) : jamais de bord noir quand un rayon sort de [0,1]² ou vient de derrière la caméra. */
vec3 sampleAllSky(vec3 dirWorld) {
    vec3 w = normalize(dirWorld);
    vec2 uvSky = vec2(atan(w.y, w.x) / (2.0 * PI) + 0.5, 0.5 - asin(clamp(w.z, -1.0, 1.0)) / PI);
    if (ubo.camUp.w > 0.5) {
        return clamp(texture(skyFallback, uvSky).rgb * max(ubo.camFwd.w, 0.01), vec3(0.0), vec3(6.0e4));
    }
    /* Repli analytique continu orienté sur le plan galactique (pôle nord et centre galactiques IAU/Hipparcos en écliptique J2000) :
       aucune étoile inventée, uniquement un fond diffus galactique et extragalactique doux évitant toute coupure noire. */
    const vec3 galNorth = vec3(-0.867666, -0.000351,  0.497147);
    const vec3 galCenter = vec3(-0.054876, -0.993821, -0.096477);
    float sinB = dot(w, galNorth);
    float cosLon = clamp(dot(w, galCenter), -1.0, 1.0);
    float band = exp(-sinB * sinB / 0.032) * (0.45 + 0.55 * smoothstep(-0.4, 1.0, cosLon));
    float bulge = exp(-sinB * sinB / 0.09) * pow(max(cosLon, 0.0), 4.0);
    vec3 col = vec3(0.0012, 0.0014, 0.0020)
             + vec3(0.0075, 0.0068, 0.0058) * band
             + vec3(0.0140, 0.0105, 0.0065) * bulge;
    return col * clamp(ubo.camFwd.w, 0.25, 4.0);
}

/* Anneau de photons et disque d'accrétion relativiste (modèle relativiste EHT, actif quand D < 100 r_s). */
vec3 evalRelativisticRing(float b, float bcPsi, float cosPsi, float sinPsi,
                          float aStar, float sinInc, float cosInc, float rIsco,
                          float diskNear, float diskMode, float rOuter, bool captured) {
    if (diskNear <= 0.001) return vec3(0.0);
    vec3 emit = vec3(0.0);
    if (!captured) {
        /* Anneau de photons (sous-anneau n >= 1 longeant exactement le contour critique de Bardeen b_c(psi)) */
        float delta = max((b - bcPsi) / max(bcPsi, 1.0), 0.0);
        float ringSharp = exp(-0.5 * (delta / 0.040) * (delta / 0.040));
        float ringHalo = 0.28 * exp(-delta / 0.24);
        if (diskMode > 0.5) {
            /* Modèle relativiste Kerr + Doppler EHT (croissant asymétrique + disque équatorial lentillé) */
            float gRing = kerrDoppler(max(rIsco, 2.6), b, cosPsi, aStar, sinInc);
            float boostRing = clamp(pow(gRing, 3.5), 0.06, 7.5);
            emit += relativisticTint(gRing) * (ringSharp * 0.95 + ringHalo * 0.35) * boostRing;

            /* Disque équatorial principal (projection inclinée + élargissement gravitationnel Beloborodov) */
            float cosSafe = max(abs(cosInc), 0.16);
            float rFlat = b * sqrt(cosPsi * cosPsi + (sinPsi * sinPsi) / (cosSafe * cosSafe));
            float rEm = max(rFlat - 1.0, 0.0);
            float inEdge = smoothstep(rIsco * 0.78, rIsco * 1.25, rEm);
            float outEdge = exp(-max(rEm - rIsco, 0.0) / 5.2) * smoothstep(rOuter, rOuter * 0.65, rEm);
            float gDisk = kerrDoppler(max(rEm, rIsco), b, cosPsi, aStar, sinInc);
            float boostDisk = clamp(pow(gDisk, 3.5), 0.05, 7.0);
            float filament = 1.0 + 0.07 * sin(3.0 * atan(sinPsi, cosPsi) + 1.5 * log(max(rEm, 1.0)));
            emit += relativisticTint(gDisk) * (0.48 * inEdge * outEdge * filament * boostDisk);

            /* Arche gravitationnelle du côté arrière du disque vue par-dessus/dessous à forte inclinaison */
            float archW = sinInc * sinInc * 0.34 * smoothstep(bcPsi, bcPsi * 1.06, b)
                        * exp(-max(b - bcPsi, 0.0) / 3.2);
            emit += relativisticTint(gRing) * archW * boostRing;
        } else {
            /* Schwarzschild exact (spin non contraint) : anneau de photons symétrique, aucune asymétrie inventée */
            emit += vec3(1.00, 0.72, 0.38) * (ringSharp * 0.52 + ringHalo * 0.14);
        }
    } else if (diskMode > 0.5 && sinInc > 0.35 && sinPsi < 0.0) {
        /* Moitié avant du disque passant devant l'ombre pour les fortes inclinaisons (i > ~20°), si r >= r_ISCO */
        float cosSafe = max(abs(cosInc), 0.16);
        float rFlat = b * sqrt(cosPsi * cosPsi + (sinPsi * sinPsi) / (cosSafe * cosSafe));
        float rEm = max(rFlat - 1.0, 0.0);
        if (rEm > rIsco * 0.85 && rEm < rOuter) {
            float inEdge = smoothstep(rIsco * 0.85, rIsco * 1.25, rEm);
            float outEdge = exp(-max(rEm - rIsco, 0.0) / 5.2) * smoothstep(rOuter, rOuter * 0.65, rEm);
            float gDisk = kerrDoppler(max(rEm, rIsco), b, cosPsi, aStar, sinInc);
            float boostDisk = clamp(pow(gDisk, 3.5), 0.05, 7.0);
            emit += relativisticTint(gDisk) * (0.42 * inEdge * outEdge * boostDisk * smoothstep(0.35, 0.75, sinInc));
        }
    }
    return emit * diskNear;
}

void main() {
    float th = pc.cam.x, asp = pc.cam.y;
    int n = clamp(int(pc.cam.z + 0.5), 0, 6);
    int nt = max(int(pc.cam.w + 0.5), 2);
    int nk = max(int(ubo.meta.y + 0.5), 2);
    int depthMode = int(ubo.camRight.w + 0.5);
    float dPix = (depthMode == 1) ? texture(depthTex, uv).r : 0.0;

    vec3 d = normalize(vec3((2.0 * uv.x - 1.0) * th * asp, (1.0 - 2.0 * uv.y) * th, 1.0));
    vec3 bhEmit = vec3(0.0);
    bool capturedAny = false;
    bool deflected = false;
    float minLensDist = 0.0;

    for (int k = 0; k < n; ++k) {
        float dLens = lensDistOf(k);
        float depthFac = 1.0;
        if (depthMode == 1 && dPix > 0.0 && dLens > 0.0) {
            if (dPix <= dLens) continue;   /* objet strictement DEVANT la lentille : déviation nulle et non masqué */
            depthFac = clamp((dPix - dLens) / dPix, 0.0, 1.0);
        }

        vec3 l = pc.lens[k].dir.xyz;
        vec3 c = cross(d, l);
        float sinc = length(c), cosc = dot(d, l);
        float chi = atan(sinc, cosc);
        if (chi < pc.lens[k].par.y) continue;   /* sur le disque d'un astre (Soleil, planète) */

        bool isHole = pc.lens[k].dir.w > 0.5;
        int slot = isHole ? clamp(int(pc.lens[k].dir.w + 0.5) - 1, 0, 1) : 0;

        vec3 perp = d - cosc * l;
        float plen = length(perp);
        if (sinc < 1e-12 || plen < 1e-7) {
            if (isHole && cosc > 0.0 && chi < pc.lens[k].par.w && safeDefl(int(pc.lens[k].par.z + 0.5)) < 0.0) {
                capturedAny = true;
                break;
            }
            continue;
        }
        vec3 p = perp / plen;   /* perpendiculaire à l, du côté de d */

        float alpha = 0.0;
        if (isHole && chi < pc.lens[k].par.w) {
            HoleUbo hu = ubo.hole[slot];
            float aStar = hu.eAlpha.w;
            float sinInc = hu.eBeta.w;
            float r0 = hu.kerr.x;
            float cosInc = hu.kerr.y;
            float rIsco = hu.kerr.z;
            int kerrBase = int(hu.kerr.w + 0.5);

            float cosPsi = clamp(dot(p, hu.eAlpha.xyz), -1.0, 1.0);
            float sinPsi = dot(p, hu.eBeta.xyz);
            float psiAbs = acos(cosPsi);

            float bcPsi = BC_SCHW;
            if (aStar > 1e-6) {
                float fk = (psiAbs / PI) * float(nk - 1);
                int ik = clamp(int(floor(fk)), 0, nk - 1);
                float b0 = safeDefl(kerrBase + ik);
                float b1 = safeDefl(kerrBase + min(ik + 1, nk - 1));
                bcPsi = mix(b0, b1, clamp(fk - float(ik), 0.0, 1.0));
            }

            float metric = (r0 > 2.0001) ? (sqrt(max(1.0 - 2.0 / r0, 1e-8)) / r0) : 0.0;
            float b = (metric > 1e-15 && chi < 0.5 * PI) ? (sinc / metric) : (r0 * sinc);

            float chiEff = chi;
            bool cap = false;
            if (aStar > 1e-6 && r0 > 2.0001) {
                float chiC0 = asin(min(1.0, BC_SCHW * metric));
                float chiCPsi = asin(min(1.0, bcPsi * metric));
                if (chi <= chiCPsi) {
                    cap = true;
                } else {
                    float dx = chi - chiCPsi;
                    float dChiC = chiCPsi - chiC0;
                    float dFd = (aStar * sinInc * cosPsi) * metric;
                    float cInf = dChiC - dFd;
                    float L = max(2.0 * chiC0, 1e-12);
                    float backTaper = clamp((PI - chi) / max(PI - chiCPsi, 1e-6), 0.0, 1.0);
                    chiEff = clamp(chiC0 + dx + cInf * (dx / (dx + L)) * backTaper, chiC0 + 1e-7, PI);
                }
            }

            if (!cap) {
                float x = (chiEff / max(pc.lens[k].par.w, 1e-12)) * float(nt - 1);
                int i = clamp(int(floor(x)), 0, nt - 1);
                int base = int(pc.lens[k].par.z + 0.5);
                float a0 = safeDefl(base + i);
                float a1 = safeDefl(base + min(i + 1, nt - 1));
                if (a0 < 0.0 || a1 < 0.0) {
                    cap = true;
                } else {
                    alpha = mix(a0, a1, clamp(x - float(i), 0.0, 1.0)) * depthFac;
                }
            }

            /* Anneau de photons et disque relativiste EHT (D < 100 r_s) */
            bhEmit += evalRelativisticRing(b, bcPsi, cosPsi, sinPsi, aStar, sinInc, cosInc, rIsco,
                                           hu.disk.x, hu.disk.y, hu.disk.z, cap);

            if (cap) {
                capturedAny = true;
                break;
            }

            float g = chi - alpha;
            d = cos(g) * l + sin(g) * p;
            /* Déviation tangentielle gravitomagnétique de Kerr (Klioner 1991 / Sereno 2003) */
            if (aStar > 1e-6 && r0 > 2.0001) {
                vec3 hatT = cross(p, l);
                float tLen = length(hatT);
                if (tLen > 1e-6) {
                    hatT /= tLen;
                    float alphaTang = (4.0 * aStar * sinInc * sinPsi / max(b * b + bcPsi * bcPsi, 1e-6))
                                    * 0.5 * (1.0 + cosc) * depthFac;
                    d = normalize(d - alphaTang * hatT);
                }
            }
        } else {
            alpha = pc.lens[k].par.x * (1.0 + cosc) / sinc * depthFac;
            float g = chi - alpha;
            d = cos(g) * l + sin(g) * p;
        }

        if (abs(alpha) > 1e-6) {
            deflected = true;
            if (dLens > 0.0 && (minLensDist == 0.0 || dLens < minLensDist)) minLensDist = dLens;
        }
    }

    vec3 col = vec3(0.0);
    if (!capturedAny) {
        vec3 dirWorld = normalize(d.x * ubo.camRight.xyz + d.y * ubo.camUp.xyz + d.z * ubo.camFwd.xyz);
        vec3 skyCol = sampleAllSky(dirWorld);
        col = skyCol;
        if (d.z > 1e-6) {
            vec2 s = vec2(0.5 + 0.5 * d.x / (d.z * th * asp), 0.5 - 0.5 * d.y / (d.z * th));
            if (all(greaterThanEqual(s, vec2(0.0))) && all(lessThanEqual(s, vec2(1.0)))) {
                bool srcIsFg = (depthMode == 1 && deflected && minLensDist > 0.0 &&
                                texture(depthTex, s).r > 0.0 && texture(depthTex, s).r <= minLensDist);
                if (!srcIsFg) {
                    vec3 sc = texture(scene, s).rgb;
                    float border = min(min(s.x, 1.0 - s.x), min(s.y, 1.0 - s.y));
                    float wScene = mix(1.0, smoothstep(0.0, 0.035, border), smoothstep(0.005, 0.025, length(s - uv)));
                    col = mix(skyCol, sc, wScene);
                }
            }
        }
    }

    col += bhEmit;

    /* Mode 2 : superposition sans déviation d'une passe premier plan HDR (astres situés devant la lentille) */
    if (depthMode == 2) {
        vec4 fg = texture(depthTex, uv);
        if (fg.a > 0.0) col = mix(col, fg.rgb, clamp(fg.a, 0.0, 1.0));
        else col += fg.rgb;
    }

    o = vec4(clamp(col, vec3(0.0), vec3(6.0e4)), 1.0);
}
