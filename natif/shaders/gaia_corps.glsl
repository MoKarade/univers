#include "orbite_galactique.glsl"
/* Étoiles Gaia DR3 (gaia.h) : lues directement dans des tampons de stockage. Même éclat et même tache que les étoiles
   du catalogue principal (etoiles.vert) : magnitude absolue G mesurée, loi en 1/d², position relative à la caméra
   soustraite en deux temps. Vitesse lue seulement si le temps a bougé depuis les mesures (J2016,0) ; par.w : milliards d'années depuis ces mesures. */
layout(std430, set = 0, binding = 0) readonly buffer Stars { uvec4 star[]; };          /* x, y, z (al), puis magnitude (demi-flottant) | couleur << 16 | drapeaux << 24 */
layout(std430, set = 0, binding = 1) readonly buffer Vel { uvec2 vel[]; };             /* vx, vy, vz en pas de 0,05 km/s (entiers 16 bits) */
layout(std430, set = 0, binding = 2) readonly buffer Col { vec4 colorOf[]; };          /* 256 pas de BP-RP -> couleur du corps noir */
struct Etat { vec4 p; vec4 v; };
layout(std430, set = 0, binding = 3) readonly buffer Orb { Etat orb[]; };        /* orbites exactes (gaia_orbites.h, orbites_pas.comp), le Soleil en dernier */
layout(set = 0, binding = 4) uniform sampler3D dust;      /* poussière 3D (voie_lactee.bin, canal g : A_V par pc), seulement si GF_POUSSIERE */
struct GalVoisine { vec4 c0; vec4 ct; vec4 axe; vec4 rr; };      /* gaia.h : cases 0-5 setGalaxies (centre à t = 0, à la date, axe + vitesse, rayon) ; 6-7 setAgeing */
layout(std430, set = 0, binding = 5) readonly buffer Voisines { GalVoisine voisines[]; };
/* Cache par traceur (gaia_traceur.comp ; cadence, 20/11/2026) : ce qui ne dépend que de l'étoile du MODÈLE (drapeau 16),
   calculé une fois par image et non plus une fois par étoile de son sous-nuage (16 fois) : orbite, poussière, vieillissement.
   Deux vec4 par étoile : place relative à la caméra et décalage d'éclat (magnitudes) ; couleur (poussière comprise) et
   facteur de lumière (négatif : étoile effacée). */
layout(std430, set = 0, binding = 6) GV_CACHE_ACCES buffer Cache { vec4 cache[]; };
const uint GV_CACHE = 0x20000000u;      /* bit de cellBase : cache à jour pour ce dessin (gaia.h, precompute) */
layout(push_constant) uniform Pc { mat4 viewProj; vec4 camHi; vec4 camLo; vec4 par; uint sun; float frac; float exact; uint cellBase; vec4 hide; GV_PUSH_SUITE } pc;   /* hide : copie de l'étoile suivie (gaia.h, setHide) */   /* par : exposition, hauteur en pixels, temps en al par (km/s), temps en Ga */
const float LY_PER_PC = 3.2615638;
#include "gaia_acc.glsl"
#include "gaia_fiable.glsl"
/* Sous-nuage d'une étoile du MODÈLE (drapeau 16, traceur qui porte la lumière de nombreuses étoiles) : GV_SOUS_NUAGE étoiles,
   une par instance du dessin (gaia.h, enableSubClouds), tirées de façon déterministe à partir du rang du traceur (sa graine).
   Lumière : part fixe GV_PART[k] (loi de puissance d'indice -0,7, la plus brillante 20 %, somme = 1 : la lumière du traceur est conservée) ; la
   table est décalée d'un traceur à l'autre. Place : boule aplatie de GV_RAYON années-lumière autour du traceur, ouverte
   en douceur entre GV_LOIN et GV_PRES de la caméra (confondues vu de loin : aucun saut) [modèle]. */
const uint GV_SOUS_NUAGE = 16u;
const float GV_PART[16] = float[](0.201985, 0.124336, 0.093612, 0.076538, 0.065470, 0.057625, 0.051731, 0.047115,
                                  0.043386, 0.040301, 0.037700, 0.035472, 0.033540, 0.031844, 0.030343, 0.029002);
const float GV_RAYON = 60.0, GV_LOIN = 20000.0, GV_PRES = 2000.0;
uint gvHash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float gvUnif(uint x) { return (float(gvHash(x)) + 0.5) / 4294967296.0; }
/* case 6 ou 7 de la table (gaia.h, setAgeing) : 16 facteurs, un par composante */
float gvCase(GalVoisine G, uint k) { vec4 v = k < 4u ? G.c0 : (k < 8u ? G.ct : (k < 12u ? G.axe : G.rr)); return v[k & 3u]; }
vec3 gvCorpsNoir(float T) {      /* couleur linéaire relative d'un corps noir (Tanner Helland linéarisée sRGB -> linéaire CIE) */
    float t = clamp(T, 1000.0, 40000.0) / 100.0;
    float r = t <= 66.0 ? 1.0 : clamp(1.2929 * pow(t - 60.0, -0.1332), 0.0, 1.0);
    float g = t <= 66.0 ? clamp(0.3901 * log(t) - 0.6318, 0.01, 1.0) : clamp(1.1298 * pow(t - 60.0, -0.0755), 0.01, 1.0);
    float b = t >= 66.0 ? 1.0 : (t <= 19.0 ? 0.01 : clamp(0.5432 * log(t - 10.0) - 1.1962, 0.01, 1.0));
    vec3 lin = pow(max(vec3(r, g, b), vec3(1e-4)), vec3(2.2));
    return lin / max(max(lin.r, lin.g), lin.b);
}

#ifndef GV_EXACT
#define GV_EXACT pc.exact      /* orbite exacte (1) ou épicycles (0) ; gaia_points.comp la donne étoile par étoile */
#endif
/* Partie propre à l'étoile (la même pour les 16 étoiles d'un sous-nuage) : place relative à la caméra p (après flou, rotation
   d'une voisine, orbite), effacement, gain du film, décalage d'éclat, vieillissement, teinte, poussière. Rend false si
   l'étoile n'est pas montrée (effacée). Code d'avant, seulement rangé à part : gaia.vert et gaia_traceur.comp l'appellent. */
bool gvTraceur(uint idx, uvec4 r, uint flags, out vec3 p, out float garde, out float gainFilm, out float mDec, out float fAge,
               out vec3 teinte, out vec3 poussiere) {
    vec3 pos = uintBitsToFloat(r.xyz), move = vec3(0.0);
    mDec = 0.0; fAge = 1.0; gainFilm = 1.0; teinte = vec3(0.0); poussiere = vec3(1.0); p = vec3(0.0);
    /* meilleur rendu, vu de loin : flou angulaire (gaia_fiable.glsl) */
    if ((pc.cellBase & GF_MODE_RENDU) != 0u && (flags & 32u) == 0u) pos = gfFlou(pos, idx, gfPoidsLoin(pc.camHi.xyz + pc.camLo.xyz, pos));
    /* orbite pas fiable (drapeau 2 absent) : montrée seulement autour d'aujourd'hui (gaia_fiable.glsl) */
    garde = (flags & 34u) != 0u ? 1.0 : gfEffacement(pc.par.w);      /* 2 : orbite fiable ; 32 : galaxie voisine */
    if (garde < 1.0e-4) return false;
    uvec2 q = (pc.par.z != 0.0 || (flags & 52u) != 0u) ? vel[idx] : uvec2(0u);      /* 16 : composante du modèle (vieillissement) */
    vec3 voisineBase = vec3(0.0);
    bool voisine = (flags & 32u) != 0u;
    if (voisine) {
        /* étoile d'une galaxie VOISINE (Andromède, Triangle, Nuages) : la galaxie se déplace en bloc le long de son centre de
           référence (centres_reference.h) ; l'étoile tourne autour de ce centre, sur un cercle, à la vitesse de rotation
           mesurée de sa galaxie au rayon où elle est (rotation solide au centre, plate au-delà) [modèle : pas d'agitation,
           pas de marées]. Rang de la galaxie : 4e entier de la vitesse. */
        GalVoisine G = voisines[uint(int(q.y) >> 16) & 15u];
        vec3 rel = pos - G.c0.xyz, a = G.axe.xyz;
        float along = dot(rel, a);
        float Rkpc = length(rel - along * a) / OG_KPC_LY;
        float w = G.axe.w * min(Rkpc / max(G.rr.x, 1e-3), 1.0) / max(Rkpc, 1e-3) * OG_K;      /* rad/Ga */
        /* agitation : chaque étoile tourne un peu plus ou moins vite (écart tiré de sa graine, écart type = agitation mesurée
           / vitesse de rotation, G.rr.y) ; sans elle, la rotation différentielle enroulerait tout en anneaux serrés */
        float u1 = gvUnif(idx * 7u + 1u), u2 = gvUnif(idx * 7u + 2u);
        w *= 1.0 + G.rr.y * sqrt(-2.0 * log(u1)) * cos(6.2831853 * u2);
        float ang = w * pc.par.w;
        rel = rel * cos(ang) + cross(a, rel) * sin(ang) + a * along * (1.0 - cos(ang));
        if (G.rr.z > 0.5) {
            /* le film du Groupe local couvre la date : l'étoile est là où le calcul unique l'a emportée, par rapport au centre
               de sa galaxie (état donné par l'appli, film_etoiles.h) ; plus de bloc rigide, les marées se voient */
            Etat e = orb[idx];
            rel = OG_M * (e.p.xyz + pc.frac * 1.0e-3 * OP_K * e.v.xyz) * OG_KPC_LY;
            if (e.v.w > 0.0) gainFilm = e.v.w;
        }
        voisineBase = G.ct.xyz;
        pos = rel;
    }
    if (pc.par.z != 0.0 && !voisine) {
        vec3 v = vec3(float(int(q.x << 16) >> 16), float(int(q.x) >> 16), float(int(q.y << 16) >> 16)) * 0.05;
        /* ligne droite mesurée, raccordée sans seuil à l'orbite calculée autour de la Galaxie (orbite_galactique.glsl) ;
           sans vitesse radiale mesurée (drapeau), elle compte pour nulle : l'étoile ne s'éloigne ni ne s'approche du Soleil
           au départ [supposé, dit à l'écran] */
        if (pc.par.w == 0.0) move = v * pc.par.z;
        else if (GV_EXACT > 0.5) {
            /* orbite exacte : état calculé au dernier pas d'un million d'années, prolongé au second ordre jusqu'à la date ;
               raccord sans seuil avec la ligne droite mesurée, comme etoiles_orbite.vert */
            float u = pc.par.w * 1.0e9 / OG_RACCORD_ANS, w = 1.0 - exp(-u * u);
            float tEtat = pc.par.w - pc.frac * 1.0e-3, h = pc.frac * 1.0e-3 * OP_K;
            /* raccord nul (à moins de ~70 ans des mesures, w vaut exactement 0 en simple précision) : mix(ligne droite, orbite, 0)
               rend la ligne droite telle quelle ; l'orbite, multipliée par zéro, n'est ni lue ni calculée (cadence, 20/11/2026 :
               32 octets par étoile, 4,5 Go par image pour 140 millions d'étoiles). L'état n'est lu que pour le gain du film. */
            if (w == 0.0) {
                move = v * pc.par.z;
                if ((flags & 16u) != 0u) {
                    Etat a = orb[idx];
                    if (a.v.w > 0.0) gainFilm = a.v.w;      /* film : lumière que Gaia, éteint, ne porte plus (film_etoiles.h) */
                }
            } else {
            Etat a = orb[idx];
            if ((flags & 16u) != 0u && a.v.w > 0.0) gainFilm = a.v.w;      /* film : lumière que Gaia, éteint, ne porte plus (film_etoiles.h) */
            Etat s = orb[pc.sun];
            /* h = 0 (film sur la carte : état écrit à la date exacte) : la position est l'état lui-même ; l'accélération,
               multipliée par zéro, n'est pas calculée (cadence, 20/11/2026). */
            vec3 xa = a.p.xyz, xs;
            if (h != 0.0) xa += h * a.v.xyz + 0.5 * h * h * accGal(a.p.xyz, tEtat);
            if ((flags & 16u) != 0u && voisines[5].c0.w > 0.5) xs = voisines[5].c0.xyz;      /* étoile du modèle : Soleil de l'appli (gaia.h, setSunGalacto) */
            else {
                xs = s.p.xyz;
                if (h != 0.0) xs += h * s.v.xyz + 0.5 * h * h * accGal(s.p.xyz, tEtat);
            }
            move = mix(v * pc.par.z, OG_M * (xa - xs) * OG_KPC_LY - pos, w);
            }
        } else move = ogDeplacement(pos, v, pc.par.z, pc.par.w);      /* épicycles, le temps que le calcul exact rattrape */
    }
    uint comp = 0u;
    float fT = 1.0;
    if ((flags & 16u) != 0u) {
        comp = (uint(int(q.y) >> 16) >> 4) & 15u;
        fAge = gvCase(voisines[6], comp);
        fT = gvCase(voisines[7], comp);
    }
    /* Structure floculente et éperons inter-bras [modèle] sur les traceurs lointains de la Voie lactée (> 1,5 kpc du Soleil,
       disque mince et bras jeunes hors barre centrale) : casse la régularité trop géométrique des bras spiraux sans toucher
       aux positions Gaia/masers mesurées autour du Soleil. */
    vec3 dgFloc = vec3(0.0);
    vec3 flocOff = vec3(0.0);
    if ((flags & 16u) != 0u && !voisine && (comp == 5u || comp == 1u)) {
        float dSunKpc = length(pos) / OG_KPC_LY;
        float wSun = smoothstep(1.5, 3.0, dSunKpc);
        if (wSun > 0.0) {
            vec3 g0 = transpose(OG_M) * pos / OG_KPC_LY + OG_SOLEIL_POS;
            float rg = length(g0.xy);
            float amp = (comp == 5u ? 1.0 : 0.50) * wSun * smoothstep(2.2, 4.0, rg);
            if (amp > 0.0) {
                float ang = atan(g0.y, g0.x);
                float wave = sin(ang * 5.0 + rg * 1.4) * 0.55 + sin(ang * 11.0 - rg * 2.3) * 0.45;
                float uSpur = gvUnif(idx * 13u + 5u);
                float spur = (uSpur < 0.28) ? (gvUnif(idx * 17u + 9u) * 0.45 + 0.12) : 0.0;
                float jitterR = (gvUnif(idx * 19u + 3u) - 0.5) * 0.35;
                float jitterT = (gvUnif(idx * 23u + 7u) - 0.5) * 0.45;
                float dR = (0.28 * wave + spur + jitterR) * amp;
                float dT = (jitterT + 0.35 * spur) * amp;
                vec2 er = g0.xy / max(rg, 1e-4), et = vec2(-er.y, er.x);
                dgFloc = vec3(er * dR + et * dT, 0.0);
                flocOff = OG_M * (dgFloc * OG_KPC_LY);
            }
        }
    }
    p = voisine ? ((voisineBase - pc.camHi.xyz) + pos) - pc.camLo.xyz : ((pos + flocOff - pc.camHi.xyz) + move) - pc.camLo.xyz;
    /* éclat rééquilibré vu de loin (gaia_fiable.glsl) : HYPOTHÈSE, décalage en millièmes de magnitude */
    if ((flags & 4u) != 0u && (pc.cellBase & GF_MODE_RENDU) != 0u) mDec = gfPoidsLoin(pc.camHi.xyz + pc.camLo.xyz, pos) * 0.001 * float(int(q.y) >> 16);
    uint cStep = (r.w >> 16) & 255u;
    teinte = colorOf[cStep].rgb;
    if ((flags & 16u) != 0u && comp == 5u && cStep >= 111u) {
        /* Traceurs HII codés à 2400 K (convention bras_mesures.py / etoiles_visibles.py) :
           rose-saumon astronomique très doux linéaire CIE, atténué pour se fondre dans les bras bleus-blancs */
        teinte = vec3(0.72, 0.42, 0.48);
        fAge *= 0.45;
    }
    if (fT > 0.0 && abs(fT - 1.0) > 1e-4) teinte *= gvCorpsNoir(5800.0 * fT) / gvCorpsNoir(5800.0);      /* teinte décalée comme la température */
    /* étoile du MODÈLE (drapeau 16) : poussière entre la caméra et l'étoile, dans la carte 3D (repère galactocentrique,
       ±16 kpc, ±2 kpc ; hors de la carte : rien). Découpage exact du segment sur la boîte [-16,16]²×[-2,2] kpc et 32 pas
       dans la zone traversée pour éviter tout crénelage d'intégration vu de loin (100 000 al). Rougissement : A_R = 0,75 A_V,
       A_B = 1,32 A_V (loi de Cardelli et al. 1989, R_V = 3,1) [approché]. */
    if ((flags & 16u) != 0u && !voisine && (pc.cellBase & GF_POUSSIERE) != 0u) {      /* galaxies voisines : hors de la carte de poussière */
        vec3 ga = transpose(OG_M) * (pc.camHi.xyz + pc.camLo.xyz) / OG_KPC_LY + OG_SOLEIL_POS;
        vec3 gb = transpose(OG_M) * (pos + move) / OG_KPC_LY + OG_SOLEIL_POS + dgFloc;
        const vec3 lo = vec3(-16.0, -16.0, -2.0), hi = vec3(16.0, 16.0, 2.0), span = vec3(32.0, 32.0, 4.0);
        vec3 d = gb - ga;
        vec3 invD = 1.0 / mix(d, vec3(1e-12), lessThan(abs(d), vec3(1e-12)));
        vec3 tA = (lo - ga) * invD, tB = (hi - ga) * invD;
        vec3 tMn = min(tA, tB), tMx = max(tA, tB);
        float t0 = max(max(max(tMn.x, tMn.y), tMn.z), 0.0);
        float t1 = min(min(min(tMx.x, tMx.y), tMx.z), 1.0);
        if (t1 > t0) {
            float av = 0.0, segPc = length(d) * (t1 - t0) * 1000.0 / 32.0;
            for (int i = 0; i < 32; ++i) {
                float u = mix(t0, t1, (float(i) + 0.5) / 32.0);
                vec3 uvw = (ga + d * u - lo) / span;
                av += textureLod(dust, uvw, 0.0).g * segPc;
            }
            poussiere = pow(vec3(10.0), -0.4 * av * vec3(0.75, 1.0, 1.32));
        }
    }
    return true;
}
