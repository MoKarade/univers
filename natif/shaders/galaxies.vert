#version 450
/* Galaxies et quasars des relevés (2MRS, 6dF, 2dF, SDSS, DESI) : direction et décalage vers le rouge mesurés.
   La table GPU contient toujours la distance comobile d0 à t = 0 ; pc.scale.x applique a(t) à la position 3D
   pour garder la luminosité intrinsèque Schechter invariante avec le temps.
   Profondeur progressive SDSS/DESI + correction K_r(z) + rejet des points sous-seuil : élimine définitivement
   l'empilement en brouillard brun-orange sur le ciel cosmique. */
layout(location = 0) in float inDx;
layout(location = 1) in float inDy;
layout(location = 2) in float inDz;
layout(location = 3) in float inZ;
layout(location = 4) in vec4 inCol;
layout(set = 0, binding = 0) uniform Table { vec4 d[65]; } table;      /* 257 distances comobiles d0 (al), pas égaux en ln(1 + z) */
layout(push_constant) uniform Pc { mat4 viewProj; vec4 cam; vec4 par; vec4 scale; } pc;
layout(location = 0) out vec3 vCol;

vec3 cieLinTemp(float T) {
    float t = clamp(T, 1800.0, 35000.0) / 100.0;
    float r = t <= 66.0 ? 1.0 : clamp(1.2929 * pow(t - 60.0, -0.1332), 0.0, 1.0);
    float g = t <= 66.0 ? clamp(0.3901 * log(t) - 0.6318, 0.0, 1.0) : clamp(1.1298 * pow(t - 60.0, -0.0755), 0.0, 1.0);
    float b = t >= 66.0 ? 1.0 : (t <= 19.0 ? 0.0 : clamp(0.5432 * log(t - 10.0) - 1.1962, 0.0, 1.0));
    vec3 lin = pow(max(vec3(r, g, b), vec3(0.0)), vec3(2.2));
    return lin / max(max(lin.r, lin.g), max(lin.b, 1e-4));
}

void main() {
    /* galaxie dessinée par galaxies_formes.h (forme mesurée, particules) : 4e octet de couleur = 128 */
    if (abs(inCol.a - 128.0 / 255.0) < 0.002) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); gl_PointSize = 0.0; vCol = vec3(0.0); return; }
    float u = clamp(log(1.0 + max(inZ, 0.0)) * pc.par.z, 0.0, 1.0) * 256.0;
    int k = min(int(u), 255);
    float a = table.d[k >> 2][k & 3], b = table.d[(k + 1) >> 2][(k + 1) & 3];
    float d0 = max(mix(a, b, u - float(k)), 1.0);
    float aScale = pc.scale.x > 0.0 ? pc.scale.x : 1.0;
    vec3 p = vec3(inDx, inDy, inDz) * (d0 * aScale) - pc.cam.xyz;

    /* Luminosité intrinsèque tirée de Schechter (Blanton et al. 2003, M* = -21,30, alpha = -1,05) avec profondeur
       progressive réaliste SDSS (r = 17,7) -> DESI BGS/LRG/ELG (r = 19,5 à 23,5) et plafond xlim <= 2,5 L*
       pour ne jamais fabriquer de monstres M = -26 à haut z. Correction K_r(z) analytique réaliste. */
    float z = max(inZ, 0.0);
    float dLum0 = max(d0 * (1.0 + z), 1.0);
    float DM = 5.0 * log(dLum0 / 32.615638) / log(10.0);
    const float MSTAR = -21.30;
    float mlim = clamp(17.7 + 7.5 * max(z - 0.12, 0.0), 17.7, 23.5);
    float xlim = min(pow(10.0, -0.4 * (mlim - DM - MSTAR)), 2.5);
    uint hs = uint(gl_VertexIndex) * 2654435761u; hs ^= hs >> 15; hs *= 0x2c1b3c6du; hs ^= hs >> 12;
    float r1 = (float(hs & 0xffffu) + 0.5) / 65536.0, r2 = (float(hs >> 16) + 0.5) / 65536.0;
    float r3 = (float((hs >> 8) & 0xffffu) + 0.5) / 65536.0;
    float x;
    if (xlim >= 1.0) {
        x = xlim - log(r1);
    } else {
        float xl = max(xlim, 1e-30);
        float a1 = log(1.0 / xl) * 0.6065, a2 = 0.2194;
        float p1 = a1 / (a1 + a2);
        x = r2 < p1 ? pow(xl, 1.0 - r1) : 1.0 - log(r1);
    }
    float kCorr = min(0.9 * z + 0.35 * z * z, 3.5);
    /* Quasars (SDSS DR16Q / DESI QSO) : distribution réaliste M_r ~ -24,5 ± 1,5 + DM + faible K_QSO (spectre bleu) */
    bool isQso = inCol.a > 0.99;
    float mQso = -24.2 - 1.5 * (r1 - 0.5) + DM + min(0.25 * z, 1.5);
    float mGal = MSTAR - 2.5 * log(max(x, 1e-30)) / log(10.0) + DM + kCorr;
    float mApp = isQso ? max(mQso, 16.0) : mGal;

    float dc = max(length(p), 1.0);
    float flux = pc.par.x * pow(10.0, -0.4 * mApp) * (d0 / dc) * (d0 / dc);
    float size = clamp(1.5 + 1.2 * log2(1.0 + flux), 1.5, 6.0) * pc.par.y / 1080.0;
    /* Longue pose propre aux galaxies (galaxies_pose.h), resserrée autour de la distance de vue pour garder un fond noir. */
    float fondu = smoothstep(0.8 * pc.par.w, 2.2 * pc.par.w, dc);
    flux *= pow(max(pc.cam.w, 1.0), 1.0 - fondu);
    if (flux < 5.0e-5) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); gl_PointSize = 0.0; vCol = vec3(0.0); return; }

    /* Teintes réalistes CIE linéaires par population : ELG bleues / spirales blanches-crème / LRG dorées (et QSO bleu-blanc),
       au lieu d'un bloc uniforme brun-rouille. */
    vec3 c;
    if (isQso) {
        c = cieLinTemp(mix(12000.0, 8000.0, clamp(z * 0.25, 0.0, 1.0)));
    } else {
        /* À z > 0,4 les relevés DESI mélangent ELG bleues (~45 %), spirales (~25 %) et LRG chaudes (~30 %). */
        float teff = r3 < 0.35 ? mix(7800.0, 6200.0, clamp(z * 0.4, 0.0, 1.0))
                   : r3 < 0.72 ? mix(5800.0, 4800.0, clamp(z * 0.5, 0.0, 1.0))
                               : mix(4400.0, 3600.0, clamp(z * 0.6, 0.0, 1.0));
        vec3 popCol = cieLinTemp(teff);
        vec3 zCol = pow(max(inCol.rgb, vec3(0.0)), vec3(2.2));
        zCol /= max(max(zCol.r, zCol.g), max(zCol.b, 1e-4));
        /* Mélange doux avec la couleur mesurée en redshift sans jamais saturer en brun-rouille. */
        c = mix(popCol, zCol, 0.28);
        c /= max(max(c.r, c.g), max(c.b, 1e-4));
    }
    vCol = c * min(flux, 3.0e4) / (size * size);
    gl_Position = pc.viewProj * vec4(p, 1.0);
    gl_PointSize = size;
}
