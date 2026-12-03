#version 450
/* Un astre vu comme une vraie sphère ou un ellipsoïde oblate (géantes gazeuses) :
   - Étoiles proches (soleil.w < 0) : 100 % opaques, assombrissement centre-bord quadratique de Claret (2000/2017),
     granulation convective 3D sans couture (échelle adaptée au rayon : fine sur naines, cellules géantes sur
     supergéantes rouges), taches magnétiques G/K/M et fine couronne chromosphérique au limbe.
   - Planètes & lunes (soleil.w > 0) : ellipsoïde oblate (Saturne/Jupiter/Uranus/Neptune), Lommel-Seeliger sur les corps
     rocheux sans atmosphère, halo atmosphérique Rayleigh au limbe, anneaux 8K de Saturne avec pénombre solaire douce,
     anneaux fins analytiques pour Uranus, Neptune et Jupiter, et exoplanètes 3D éclairées par leur étoile hôte. */
layout(set = 0, binding = 0) uniform sampler2D carte;
layout(set = 0, binding = 1) uniform sampler2D anneau;
layout(push_constant) uniform Pc {
    vec4 centre;   /* xyz : direction caméra -> centre (unitaire) ; w : rayon équatorial / distance */
    vec4 droite;   /* xyz : axe droit de la caméra ; w : tan(demi-champ) x rapport largeur/hauteur */
    vec4 haut;     /* xyz : axe haut ; w : tan(demi-champ) */
    vec4 avant;    /* xyz : axe de visée ; w : taille angulaire d'un pixel */
    vec4 soleil;   /* xyz : direction astre -> étoile ; w : gain (négatif : l'astre brille par lui-même) */
    vec4 rot0;     /* lignes matrice écliptique -> corps ; w : bord intérieur des anneaux (en R_eq ; 0 : aucun) */
    vec4 rot1;     /* w : bord extérieur des anneaux (en R_eq) */
    vec4 rot2;     /* xyz : pôle nord de l'astre ; w : 1 si binding 1 = carte des lumières de nuit */
    vec4 ombre;    /* >0 : occulteur (xyz centre en R_eq, w rayon) ; -1 : étoile ; -2 : Soleil teinté ; -3 : exoplanète */
    vec4 ombre2;   /* planète : (rs_sun, nightGain, aplatissement f, surfMode) ; étoile : (Teff_kK, logR, seed, phase) */
} pc;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
const float PI = 3.14159265358979;

/* Bruit 3D déterministe sans couture (sur normale objet nb) pour granulation convective, taches et bandes exoplanètes. */
float hash31(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}
float noise3(vec3 x) {
    vec3 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = hash31(i + vec3(0.0, 0.0, 0.0)), n100 = hash31(i + vec3(1.0, 0.0, 0.0));
    float n010 = hash31(i + vec3(0.0, 1.0, 0.0)), n110 = hash31(i + vec3(1.0, 1.0, 0.0));
    float n001 = hash31(i + vec3(0.0, 0.0, 1.0)), n101 = hash31(i + vec3(1.0, 0.0, 1.0));
    float n011 = hash31(i + vec3(0.0, 1.0, 1.0)), n111 = hash31(i + vec3(1.0, 1.0, 1.0));
    float nx00 = mix(n000, n100, f.x), nx10 = mix(n010, n110, f.x);
    float nx01 = mix(n001, n101, f.x), nx11 = mix(n011, n111, f.x);
    return mix(mix(nx00, nx10, f.y), mix(nx01, nx11, f.y), f.z);
}
float fbm3(vec3 p) {
    float v = 0.0, a = 0.5;
    for (int i = 0; i < 4; ++i) {
        v += a * noise3(p);
        p = p * 2.03 + vec3(17.1, 31.7, 11.3);
        a *= 0.5;
    }
    return v;
}
/* Motif cellulaire convectif (granules brillants séparés par des sillons plus sombres). */
float granule3(vec3 p) {
    float n1 = noise3(p), n2 = noise3(p * 2.1 + vec3(5.3, 9.1, 2.7));
    float cell = 1.0 - abs(2.0 * n1 - 1.0);
    return clamp(cell * 0.72 + n2 * 0.28, 0.0, 1.0);
}

/* Opacité et teinte des anneaux à la distance r (en R_eq), 0 hors des anneaux.
   mode 6 : carte 8K de Saturne ; mode 5 : Jupiter ; mode 7 : Uranus ; mode 8 : Neptune. */
float ringAlpha(float r, int mode, out vec3 colour) {
    colour = vec3(0.0);
    if (pc.rot0.w <= 0.0 || r <= pc.rot0.w || r >= pc.rot1.w) return 0.0;
    if (mode == 6) {
        vec4 t = textureLod(anneau, vec2((r - pc.rot0.w) / (pc.rot1.w - pc.rot0.w), 0.5), 0.0);
        colour = t.rgb;
        return t.a;
    }
    if (mode == 7) {
        /* Uranus : anneaux sombres étroits (6,5,4, alpha, beta, eta, gamma, delta, epsilon à ~2,00 R_eq). */
        float a = 0.0;
        a += 0.34 * exp(-pow((r - 2.001) / 0.014, 2.0));     /* epsilon */
        a += 0.14 * exp(-pow((r - 1.890) / 0.009, 2.0));     /* delta */
        a += 0.16 * exp(-pow((r - 1.863) / 0.008, 2.0));     /* gamma */
        a += 0.12 * exp(-pow((r - 1.846) / 0.010, 2.0));     /* eta */
        a += 0.14 * exp(-pow((r - 1.787) / 0.009, 2.0));     /* beta */
        a += 0.14 * exp(-pow((r - 1.750) / 0.009, 2.0));     /* alpha */
        a += 0.08 * exp(-pow((r - 1.660) / 0.025, 2.0));     /* 4, 5, 6 */
        colour = vec3(0.24, 0.28, 0.32);
        return clamp(a, 0.0, 0.45);
    }
    if (mode == 8) {
        /* Neptune : anneaux fins Adams (~2,541 R_eq) et Le Verrier (~2,148 R_eq). */
        float a = 0.16 * exp(-pow((r - 2.541) / 0.012, 2.0))
                + 0.09 * exp(-pow((r - 2.148) / 0.014, 2.0))
                + 0.04 * exp(-pow((r - 2.310) / 0.030, 2.0));
        colour = vec3(0.28, 0.34, 0.44);
        return clamp(a, 0.0, 0.22);
    }
    if (mode == 5) {
        /* Jupiter : anneau principal poussiéreux ténu (1,713 à 1,804 R_eq). */
        float u = (r - pc.rot0.w) / max(pc.rot1.w - pc.rot0.w, 1e-4);
        float a = 0.055 * smoothstep(0.0, 0.2, u) * (1.0 - smoothstep(0.75, 1.0, u));
        colour = vec3(0.42, 0.34, 0.26);
        return a;
    }
    return 0.0;
}

float hidden(float d, float rs, float ro) {
    if (d >= rs + ro) return 0.0;
    if (d <= abs(ro - rs)) return ro >= rs ? 1.0 : (ro * ro) / (rs * rs);
    float a = rs * rs * acos(clamp((d * d + rs * rs - ro * ro) / (2.0 * d * rs), -1.0, 1.0))
            + ro * ro * acos(clamp((d * d + ro * ro - rs * rs) / (2.0 * d * ro), -1.0, 1.0))
            - 0.5 * sqrt(max((-d + rs + ro) * (d + rs - ro) * (d - rs + ro) * (d + rs + ro), 0.0));
    return clamp(a / (PI * rs * rs), 0.0, 1.0);
}

void main() {
    vec2 ndc = uv * 2.0 - 1.0;
    vec3 d = normalize(pc.avant.xyz + ndc.x * pc.droite.w * pc.droite.xyz - ndc.y * pc.haut.w * pc.haut.xyz);
    vec3 C = pc.centre.xyz, N = pc.rot2.xyz, S = pc.soleil.xyz;
    float rho = pc.centre.w;
    bool isStar = pc.soleil.w < 0.0;
    int mode = isStar ? 0 : int(pc.ombre2.w + 0.5);
    float flattening = isStar ? 0.0 : clamp(pc.ombre2.z, 0.0, 0.25);
    float invB = 1.0 / max(1.0 - flattening, 0.5);

    /* Intersection rayon-ellipsoïde oblate (exactement sphère lorsque flat = 0). */
    vec3 Cb = vec3(dot(pc.rot0.xyz, C), dot(pc.rot1.xyz, C), dot(pc.rot2.xyz, C));
    vec3 db = vec3(dot(pc.rot0.xyz, d), dot(pc.rot1.xyz, d), dot(pc.rot2.xyz, d));
    vec3 Cs = vec3(Cb.x, Cb.y, Cb.z * invB);
    vec3 ds = vec3(db.x, db.y, db.z * invB);
    float ds2 = dot(ds, ds);
    float dsLen = sqrt(ds2);
    vec3 dsn = ds / dsLen;
    float bs = dot(dsn, Cs);
    vec3 ps = Cs - bs * dsn;
    float missScaled = length(ps);
    float pixScaled = pc.avant.w * dsLen;
    float cover = bs > 0.0 ? clamp((rho - missScaled) / max(pixScaled, 1e-7) + 0.5, 0.0, 1.0) : 0.0;

    float sScaled = sqrt(max(rho * rho - missScaled * missScaled, 0.0));
    float tSphere = cover > 0.0 ? (bs - sScaled) / dsLen : 1e30;
    vec3 hs = -ps - dsn * sScaled;                       /* point touché en repère corps étiré */
    vec3 hb = vec3(hs.x, hs.y, hs.z / invB);             /* point touché en repère corps réel */
    vec3 hp = pc.rot0.xyz * hb.x + pc.rot1.xyz * hb.y + pc.rot2.xyz * hb.z;
    vec3 nb = normalize(vec3(hb.x, hb.y, hb.z * invB * invB));
    vec3 n = normalize(pc.rot0.xyz * nb.x + pc.rot1.xyz * nb.y + pc.rot2.xyz * nb.z);

    float lon = (abs(nb.x) + abs(nb.y) > 0.0) ? atan(nb.y, nb.x) : 0.0;
    float lat = asin(clamp(nb.z, -1.0, 1.0));
    float u1 = lon / (2.0 * PI) + 0.5, u2 = fract(u1 + 0.5);
    vec2 tc = vec2(u1, 0.5 - lat / PI);
    float du1x = dFdx(u1), du2x = dFdx(u2);
    float du1y = dFdy(u1), du2y = dFdy(u2);
    vec2 ddx = vec2(abs(du1x) <= abs(du2x) ? du1x : du2x, dFdx(tc.y));
    vec2 ddy = vec2(abs(du1y) <= abs(du2y) ? du1y : du2y, dFdy(tc.y));

    vec4 res = vec4(0.0);
    if (cover > 0.0) {
        vec3 albedo = textureGrad(carte, tc, ddx, ddy).rgb;
        if (pc.ombre.w < -2.5) {
            /* Exoplanète 3D procédurale (surface non cartographiée, modèle selon rayon & Teq). */
            float seed = pc.ombre2.x;
            float teqK = pc.ombre2.y * 1000.0;
            vec3 base = pc.ombre.xyz;
            if (mode == 13 || mode == 12) {
                /* Géante gazeuse / mini-Neptune : bandes zonales douces + turbulence. */
                float turb = fbm3(nb * 5.0 + vec3(seed, seed * 1.7, 0.0));
                float band = 0.5 + 0.5 * sin(lat * (mode == 13 ? 16.0 : 9.0) + turb * 2.4);
                albedo = mix(base * 0.72, base * 1.18, band);
            } else if (mode == 11) {
                /* Planète tempérée : océans + continents + voile nuageux doux. */
                float cont = smoothstep(0.48, 0.56, fbm3(nb * 3.8 + vec3(seed, 2.3, seed)));
                float cld = smoothstep(0.56, 0.78, fbm3(nb * 6.5 + vec3(1.1, seed, 4.7)));
                vec3 land = vec3(0.32, 0.44, 0.24);
                albedo = mix(mix(base, land, cont), vec3(0.88, 0.90, 0.94), cld * 0.45);
            } else {
                /* Planète rocheuse / super-Terre : relief subtil. */
                float g = fbm3(nb * 7.0 + vec3(seed, 1.3, seed * 0.5));
                albedo = base * (0.72 + 0.56 * g);
            }
            float mu0 = max(dot(n, S), 0.0);
            float muV = max(dot(n, -d), 0.0);
            float illum = (mode == 10) ? (mu0 / max(mu0 + muV, 0.05)) * 1.85 * smoothstep(-0.04, 0.12, dot(n, S)) : mu0;
            vec3 c = albedo * pc.soleil.w * illum;
            /* Halo atmosphérique doux pour planètes à atmosphère. */
            if (mode >= 11) {
                vec3 atm = mode == 11 ? vec3(0.32, 0.58, 1.0) : mode == 12 ? vec3(0.36, 0.76, 0.96) : vec3(0.88, 0.70, 0.44);
                float rim = pow(1.0 - muV, 3.0) * smoothstep(-0.22, 0.45, dot(n, S));
                c += atm * rim * 0.55;
            }
            /* Émission thermique nocturne/diurne pour mondes très chauds (Teq > 1100 K). */
            if (teqK > 1100.0) {
                float glow = clamp((teqK - 1100.0) / 1400.0, 0.0, 1.0);
                c += vec3(1.0, 0.22, 0.04) * glow * (0.35 + 0.65 * mu0) * 1.4;
            }
            res = vec4(c, cover);
        } else if (isStar) {
            float mu = max(dot(n, -d), 0.0);
            bool isBlackHole = (pc.ombre.w < -0.5 && pc.ombre.w > -1.5 && pc.ombre2.x <= 0.0);
            if (isBlackHole) {
                res = vec4(vec3(0.0), cover);
            } else {
                float teffK = max(pc.ombre2.x * 1000.0, 2200.0);
                float logR = pc.ombre2.y;
                float seed = pc.ombre2.z;
                /* Assombrissement centre-bord quadratique de Claret (2000/2017) dépendant de Teff. */
                float tWarm = clamp((teffK - 3000.0) / 12000.0, 0.0, 1.0);
                float clU1 = mix(0.54, 0.18, tWarm);
                float clU2 = mix(0.24, 0.22, tWarm);
                float om = 1.0 - mu;
                float limb = max(1.0 - clU1 * om - clU2 * om * om, 0.12);

                vec3 surfCol;
                if (pc.ombre.w < -1.5) {
                    surfCol = albedo * pc.ombre.xyz;     /* Soleil à une autre date : carte 8K teintée */
                } else if (pc.ombre.w < -0.5) {
                    /* Photosphère procédurale réaliste : granulation convective (fine sur naines, cellules géantes sur géantes). */
                    vec3 base = pc.ombre.xyz;
                    float giantW = smoothstep(0.4, 2.2, logR);
                    float freq = mix(34.0, 5.2, giantW);
                    vec3 pAnim = nb * freq + vec3(seed * 3.1, seed * 1.9, pc.ombre2.w * 0.002);
                    float gran = granule3(pAnim);
                    float fine = fbm3(nb * (freq * 2.4) + vec3(seed, 4.1, 7.3));
                    float contrast = mix(0.22, 0.52, giantW);
                    float tempMod = mix(1.0 - contrast, 1.0 + contrast * 0.85, gran * 0.7 + fine * 0.3);
                    /* Taches stellaires magnétiques discrètes sur étoiles convectives (G/K/M). */
                    if (teffK < 6500.0 && giantW < 0.7) {
                        float latBand = exp(-pow((abs(lat) - 0.35) / 0.32, 2.0));
                        float sp = fbm3(nb * 5.5 + vec3(seed * 7.3, 1.7, seed * 2.9));
                        float spot = smoothstep(0.73, 0.82, sp) * latBand;
                        tempMod *= (1.0 - 0.58 * spot);
                    }
                    /* Cellules chaudes légèrement plus blanches, sillons intergranulaires légèrement plus rouges. */
                    vec3 coolShift = vec3(1.0, 0.76, 0.52);
                    vec3 hotShift  = vec3(1.0, 1.04, 1.08);
                    surfCol = base * mix(coolShift, hotShift, clamp(gran, 0.0, 1.0)) * tempMod;
                } else {
                    surfCol = albedo;                     /* Soleil aujourd'hui : carte 8K */
                }
                vec3 c = surfCol * (-pc.soleil.w) * limb;
                /* Fine chromosphère lumineuse au limbe. */
                float rim = pow(1.0 - mu, 4.0);
                c += surfCol * (-pc.soleil.w) * rim * 0.22;
                res = vec4(c, cover);
            }
        } else {
            /* Planète ou lune éclairée par le Soleil. */
            float mu0 = max(dot(n, S), 0.0);
            float muV = max(dot(n, -d), 0.0);
            float light = mu0;
            if (mode == 1) {
                /* Régolithe sans atmosphère (Lune, Mercure, Pluton, lunes) : loi de Lommel-Seeliger (plus plate au limbe). */
                float ls = (mu0 / max(mu0 + muV, 0.04)) * 1.9;
                light = mix(mu0, ls, 0.72) * smoothstep(-0.03, 0.08, dot(n, S));
            } else if (mode == 4) {
                /* Mars : mélange régolithe + poussière atmosphérique fine. */
                float ls = (mu0 / max(mu0 + muV, 0.05)) * 1.8;
                light = mix(mu0, ls, 0.35);
            }
            float sn = dot(S, N);
            if (pc.rot0.w > 0.0 && abs(sn) > 1e-5) {                      /* ombre des anneaux sur la planète */
                float tr = -dot(hp, N) / sn;
                if (tr > 0.0) {
                    vec3 rc;
                    light *= 1.0 - ringAlpha(length(hp + S * tr) / rho, mode, rc);
                }
            }
            if (pc.ombre.w > 0.0) {                                       /* éclipse par un autre astre */
                vec3 v = pc.ombre.xyz - hp / rho;
                float along = dot(v, S);
                if (along > 0.0) {
                    float sep = atan(length(v - along * S), along);
                    float ro = asin(clamp(pc.ombre.w / length(v), 0.0, 1.0));
                    light *= 1.0 - hidden(sep, pc.ombre2.x, ro);
                }
            }
            vec3 c = albedo * pc.soleil.w * light;
            /* Fine diffusion atmosphérique Rayleigh / Mie au limbe (côté jour et crépuscule). */
            if (mode >= 2 && mode <= 9) {
                vec3 atmCol = vec3(0.32, 0.56, 1.0);
                float atmStr = 0.0;
                if (mode == 2)      { atmCol = vec3(0.28, 0.56, 1.00); atmStr = 0.65; }      /* Terre */
                else if (mode == 3) { atmCol = vec3(0.96, 0.78, 0.45); atmStr = 0.55; }      /* Vénus */
                else if (mode == 4) { atmCol = vec3(0.92, 0.52, 0.34); atmStr = 0.32; }      /* Mars */
                else if (mode == 5) { atmCol = vec3(0.86, 0.74, 0.58); atmStr = 0.22; }      /* Jupiter */
                else if (mode == 6) { atmCol = vec3(0.90, 0.80, 0.58); atmStr = 0.22; }      /* Saturne */
                else if (mode == 7) { atmCol = vec3(0.55, 0.86, 0.92); atmStr = 0.32; }      /* Uranus */
                else if (mode == 8) { atmCol = vec3(0.25, 0.50, 1.00); atmStr = 0.40; }      /* Neptune */
                else if (mode == 9) { atmCol = vec3(0.95, 0.62, 0.22); atmStr = 0.70; }      /* Titan */
                float rim = pow(1.0 - muV, 3.2) * smoothstep(-0.22, 0.40, dot(n, S));
                c += atmCol * pc.soleil.w * rim * atmStr;
            }
            if (pc.rot2.w > 0.5) {                                        /* lumières de nuit (Terre) */
                vec3 night = textureGrad(anneau, tc, ddx, ddy).rgb;
                c += night * pc.ombre2.y * smoothstep(0.05, -0.12, dot(n, S));
            }
            res = vec4(c, cover);
        }
    } else if (isStar && bs > 0.0 && pc.ombre2.x > 0.0) {
        /* Couronne stellaire douce juste hors du disque opaque (1,0 à 1,16 rayon). */
        float rNorm = missScaled / max(rho, 1e-7);
        if (rNorm < 1.16) {
            float glow = exp(-18.0 * max(rNorm - 1.0, 0.0)) * (1.0 - smoothstep(1.08, 1.16, rNorm));
            vec3 corCol = (pc.ombre.w < -0.5 && pc.ombre.w > -1.5) ? pc.ombre.xyz : vec3(1.0, 0.96, 0.88);
            res = vec4(corCol * (-pc.soleil.w) * 0.28, clamp(glow * 0.45, 0.0, 1.0));
        }
    }

    float dn = dot(d, N);
    if (!isStar && pc.rot0.w > 0.0 && abs(dn) > 1e-6) {
        float t = dot(C, N) / dn;                   /* où le rayon de vue traverse le plan des anneaux */
        if (t > 0.0) {
            vec3 h = d * t - C;
            vec3 rc;
            float a = ringAlpha(length(h) / rho, mode, rc);
            if (a > 0.0) {
                /* Ombre de la planète oblate sur les anneaux avec pénombre solaire douce. */
                vec3 hbR = vec3(dot(pc.rot0.xyz, h), dot(pc.rot1.xyz, h), dot(pc.rot2.xyz, h) * invB);
                vec3 SbR = normalize(vec3(dot(pc.rot0.xyz, S), dot(pc.rot1.xyz, S), dot(pc.rot2.xyz, S) * invB));
                float bsR = dot(hbR, SbR);
                float lit = 1.0;
                if (bsR < 0.0) {
                    float perpR = length(hbR - bsR * SbR);
                    float pen = max(abs(bsR) * max(pc.ombre2.x, 0.001), rho * 0.008);
                    lit = smoothstep(rho - pen, rho + pen, perpR);
                }
                rc *= pc.soleil.w * lit;
                vec3 under = res.rgb * res.a;
                if (t < tSphere) res = vec4(rc * a + under * (1.0 - a), a + res.a * (1.0 - a));
                else res = vec4(under + rc * a * (1.0 - res.a), res.a + a * (1.0 - res.a));
                res.rgb /= max(res.a, 1e-5);
            }
        }
    }
    if (res.a <= 0.0) discard;
    o = res;
}
