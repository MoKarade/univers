/* --------------------------------------------------------------------------
   S6 — Lumière déviée par un trou noir (métrique de Schwarzschild, sans rotation : la rotation de
   Sagittarius A* et de M87* n'est pas mesurée de façon sûre). Unités géométriques : M = GM/c² = 1.
   Pour un observateur immobile à la distance r, un rayon de vue faisant l'angle ψ avec la direction du
   trou noir a le paramètre d'impact b = r sin ψ / √(1 − 2/r). On suit ce rayon à rebours jusqu'à l'infini
   et on rend l'angle Δφ balayé autour du trou noir (−1 s'il tombe dedans : l'ombre).
   Équation de l'orbite des photons : (du/dφ)² = 1/b² − u²(1 − 2u), avec u = 1/r.
   Valable pour r > 3 (hors de la sphère des photons) ; la page coupe l'image en deçà de LENS_RMIN.
   -------------------------------------------------------------------------- */
const LENS_N = 1200;                 /* pas d'intégration (écart au développement publié < 2 % du second ordre) */
const LENS_MAXPHI = 4 * Math.PI;     /* au-delà de deux tours, la valeur est plafonnée (anneaux trop fins pour l'écran) */
const LENS_RMIN = 3.1;               /* en deçà, hors du domaine du calcul : image coupée, « inconnu » */
const GM_C2_SUN = 1476.625;          /* GM☉/c² en mètres */

/** ∫ du / √F(u) de ua à u0, où F s'annule en u0 (point de rebroussement) : changement u = u0(1 − w²), sans singularité. */
function lensTurnInt(Finv, ua, u0) {
  const wa = Math.sqrt(Math.max(0, 1 - ua / u0)); let s = 0;
  for (let k = 0; k < LENS_N; k++) { const w = (k + 0.5) / LENS_N * wa, u = u0 * (1 - w * w), F = Finv(u); if (F > 0) s += 2 * u0 * w / Math.sqrt(F); }
  return s * wa / LENS_N;
}

/** Angle balayé par le rayon vu sous l'angle psi depuis la distance r (en M) ; −1 s'il est capturé. */
function lensDphi(r, psi) {
  const sp = Math.sin(psi), b = r * sp / Math.sqrt(1 - 2 / r), uo = 1 / r, ib2 = 1 / (b * b);
  const F = u => ib2 - u * u * (1 - 2 * u);
  if (psi >= Math.PI / 2) return Math.min(lensTurnInt(F, 0, uo), LENS_MAXPHI);      /* le rayon s'éloigne : de r jusqu'à l'infini (u = uo(1 − w²) traite le cas tangent) */
  if (b <= Math.sqrt(27)) return -1;                                                  /* il plonge sous la sphère des photons : capturé */
  let lo = 0, hi = 1 / 3; for (let k = 0; k < 80; k++) { const m = 0.5 * (lo + hi); if (m * m * (1 - 2 * m) < ib2) lo = m; else hi = m; }
  const u0 = 0.5 * (lo + hi);                                                         /* plus petite distance au trou noir */
  return Math.min(lensTurnInt(F, uo, u0) + lensTurnInt(F, 0, u0), LENS_MAXPHI);
}

/** Rayon angulaire de l'ombre vu depuis r : b = √27 M. */
const lensPsiC = r => Math.asin(Math.min(1, Math.sqrt(27) * Math.sqrt(1 - 2 / r) / r));

/** Table pour le shader : n angles ψ = ψc + e^l, l régulier de l0 à l1 (dense près du bord de l'ombre, à toutes les échelles) ;
 *  on garde la déviation α = Δφ − (π − ψ), petite loin du trou noir, pour qu'elle reste précise. */
function lensLut(r, n) {
  const psiC = lensPsiC(r), l0 = Math.log(1e-6 * Math.max(psiC, 1e-9)), l1 = Math.log(Math.PI - psiC), a = new Float32Array(n);
  for (let i = 0; i < n; i++) { const psi = psiC + Math.exp(l0 + i / (n - 1) * (l1 - l0)), d = lensDphi(r, psi); a[i] = d < 0 ? 0 : d - (Math.PI - psi); }
  return { psiC, l0, l1, alpha: a, n };
}

/** Lecture de la table, comme le shader final (40_render.js, lensed) : −1 dans l'ombre. */
function lensLookup(T, psi) {
  if (psi <= T.psiC) return -1;
  const x = Math.min(Math.max((Math.log(psi - T.psiC) - T.l0) / (T.l1 - T.l0), 0), 1) * (T.n - 1), i = Math.min(Math.floor(x), T.n - 2), f = x - i;
  return (Math.PI - psi) + T.alpha[i] * (1 - f) + T.alpha[i + 1] * f;
}

/** Direction d'où vient la lumière vue dans la direction v (unitaire), le trou noir étant dans la direction c (unitaire) :
 *  s = cos Δφ · r̂ + sin Δφ · t̂, r̂ = −c (du trou noir vers la caméra), t̂ dans le plan (v, c). Même calcul que le shader. */
function lensSource(T, v, c) {
  const cp = v[0] * c[0] + v[1] * c[1] + v[2] * c[2], x = [v[1] * c[2] - v[2] * c[1], v[2] * c[0] - v[0] * c[2], v[0] * c[1] - v[1] * c[0]], sp = Math.hypot(x[0], x[1], x[2]);
  const d = lensLookup(T, Math.atan2(sp, cp)); if (d < 0) return null;
  const t = [0, 1, 2].map(k => (v[k] + cp * -c[k]) / Math.max(sp, 1e-12));
  return [0, 1, 2].map(k => Math.cos(d) * -c[k] + Math.sin(d) * t[k]);
}

/* --------------------------------------------------------------------------
   Métrique de Kerr : contour d'ombre critique exact (Bardeen 1973 ; Bardeen, Press & Teukolsky 1972).
   Aligné sur natif/src/deviation.h :
     - unités géométriques r_g = G M / c² = 1 ;
     - axe de spin projeté selon +beta ; alpha < 0 (psi = pi) : côté prograde (bord aplati en « D ») ;
       alpha > 0 (psi = 0) : côté rétrograde (bord bombé) ;
     - se réduit EXACTEMENT à 3√3 ≈ 5,1961524227 pour a* = 0 (Schwarzschild).
   -------------------------------------------------------------------------- */
const KERR_SHADOW_SCHW = Math.sqrt(27);

const KERR_OBJECTS = {
  'M87*': {
    name: 'M87*',
    aStar: 0.90,
    incDeg: 17.0,
    paDeg: 288.0,
    constrained: true,
    status: 'modèle relativiste contraint (EHT)',
    source: 'EHT Collaboration 2019 (ApJL 875, L5) / EHT 2021 (ApJL 910, L13) : i ≈ 17°, modèle MAD prograde a* = 0,90.',
  },
  'Sagittarius A*': {
    name: 'Sagittarius A*',
    aStar: 0.50,
    incDeg: 30.0,
    paDeg: 0.0,
    constrained: true,
    status: 'modèle relativiste contraint (EHT)',
    source: 'EHT Collaboration 2022 (ApJL 930, L16) / EHT 2024 (ApJL 964, L26) : i < 50°, modèle MAD prograde i = 30°, a* = 0,50.',
  },
  'Cygnus X-1': {
    name: 'Cygnus X-1',
    aStar: 0.99,
    incDeg: 27.51,
    paDeg: 0.0,
    constrained: true,
    status: 'modèle relativiste contraint (rayons X)',
    source: 'Miller-Jones et al. 2021 (Science 371, 1046) : spin extrême contraint a* > 0,99, i = 27,5°.',
  },
};

function knownKerrParams(name) {
  if (name === 'M87*' || name === 'M87 (NGC 4486)') return KERR_OBJECTS['M87*'];
  if (name === 'Sagittarius A*' || name === 'Sgr A*') return KERR_OBJECTS['Sagittarius A*'];
  if (name === 'Cygnus X-1' || name === 'Cyg X-1') return KERR_OBJECTS['Cygnus X-1'];
  return {
    name: name || '',
    aStar: 0.0,
    incDeg: 90.0,
    paDeg: 0.0,
    constrained: false,
    status: 'Schwarzschild exact (spin non contraint)',
    source: 'Métrique de Schwarzschild (spin non mesuré de façon sûre).',
  };
}

function kerrClampA(aStar) { return Math.min(0.998, Math.max(0.0, Math.abs(aStar || 0))); }

/** Horizon externe de Kerr r_+ = 1 + √(1 − a*²) en G M / c². */
function kerrHorizon(aStar) {
  const a = kerrClampA(aStar);
  return 1.0 + Math.sqrt(Math.max(0.0, 1.0 - a * a));
}

/** Orbite circulaire stable la plus interne (ISCO, Bardeen, Press & Teukolsky 1972) en G M / c². */
function kerrIsco(aStar, prograde) {
  const a = kerrClampA(aStar);
  const pro = prograde === undefined ? true : !!prograde;
  if (a < 1e-12) return 6.0;
  const z1 = 1.0 + Math.cbrt(1.0 - a * a) * (Math.cbrt(1.0 + a) + Math.cbrt(1.0 - a));
  const z2 = Math.sqrt(3.0 * a * a + z1 * z1);
  const term = Math.sqrt(Math.max(0.0, (3.0 - z1) * (3.0 + z1 + 2.0 * z2)));
  return pro ? (3.0 + z2 - term) : (3.0 + z2 + term);
}

/** Rayons des orbites équatoriales de photons (prograde et rétrograde) en G M / c². */
function kerrPhotonRadii(aStar) {
  const a = kerrClampA(aStar);
  return {
    rPro: 2.0 * (1.0 + Math.cos((2.0 / 3.0) * Math.acos(-a))),
    rRetro: 2.0 * (1.0 + Math.cos((2.0 / 3.0) * Math.acos(a))),
  };
}

/** Rayon de l'orbite polaire de photons (xi = 0) en G M / c². */
function kerrPolarPhotonRadius(aStar) {
  const a = kerrClampA(aStar);
  if (a < 1e-9) return 3.0;
  const rr = kerrPhotonRadii(a);
  let lo = rr.rPro, hi = rr.rRetro;
  const a2 = a * a;
  for (let it = 0; it < 64; it++) {
    const m = 0.5 * (lo + hi);
    const g = m * m * (m - 3.0) + a2 * (m + 1.0);
    if (g < 0.0) lo = m; else hi = m;
  }
  return 0.5 * (lo + hi);
}

/** Paramètres d'impact conservés (xi = L_z / E, eta = Q / E²) d'une orbite sphérique de photons à r. */
function kerrXiEta(a, r) {
  const a2 = a * a, rm1 = r - 1.0, rm3 = r - 3.0;
  return {
    xi: -(r * r * (r - 3.0) + a2 * (r + 1.0)) / (a * rm1),
    eta: -r * r * r * (r * rm3 * rm3 - 4.0 * a2) / (a2 * rm1 * rm1),
  };
}

/** Rayon de l'ombre de Kerr vue par le pôle (i = 0 ou pi) en G M / c². */
function kerrFaceOnShadowRadius(aStar) {
  const a = kerrClampA(aStar);
  if (a < 1e-9) return KERR_SHADOW_SCHW;
  const rp = kerrPolarPhotonRadius(a), a2 = a * a, rm1 = rp - 1.0;
  const etaPolar = (4.0 * rp * rp * rp - a2 * (rp + 1.0) * (rp + 1.0) / rp) / (rm1 * rm1);
  return Math.sqrt(Math.max(0.0, etaPolar + a2));
}

/** Intervalle [r1, r2] des rayons d'orbites sphériques de photons formant le contour critique à l'inclinaison incRad. */
function kerrShadowRadiusRange(aStar, incRad) {
  const a = kerrClampA(aStar);
  const sinI = Math.abs(Math.sin(incRad)), cosI = Math.cos(incRad);
  const rPol = kerrPolarPhotonRadius(a);
  if (a < 1e-6 || sinI < 1e-6) return [rPol, rPol];
  const rr = kerrPhotonRadii(a);
  const cotI = cosI / sinI, cot2 = cotI * cotI, a2cos2 = a * a * cosI * cosI;
  const beta2 = r => { const q = kerrXiEta(a, r); return q.eta + a2cos2 - q.xi * q.xi * cot2; };
  let r1, r2;
  if (beta2(rr.rPro) >= 0.0) {
    r1 = rr.rPro;
  } else {
    let lo = rr.rPro, hi = rPol;
    for (let it = 0; it < 64; it++) { const m = 0.5 * (lo + hi); if (beta2(m) < 0.0) lo = m; else hi = m; }
    r1 = hi;
  }
  if (beta2(rr.rRetro) >= 0.0) {
    r2 = rr.rRetro;
  } else {
    let lo = rPol, hi = rr.rRetro;
    for (let it = 0; it < 64; it++) { const m = 0.5 * (lo + hi); if (beta2(m) > 0.0) lo = m; else hi = m; }
    r2 = lo;
  }
  return [r1, r2];
}

/** Point (alpha, beta >= 0, rPh) du contour critique de Kerr (Bardeen 1973) pour r dans [r1, r2]. */
function kerrShadowAtR(aStar, incRad, r) {
  const a = kerrClampA(aStar);
  const sinI = Math.abs(Math.sin(incRad)), cosI = Math.cos(incRad);
  if (a < 1e-6) return { alpha: 0.0, beta: KERR_SHADOW_SCHW, rPh: 3.0 };
  if (sinI < 1e-6) return { alpha: 0.0, beta: kerrFaceOnShadowRadius(a), rPh: kerrPolarPhotonRadius(a) };
  const q = kerrXiEta(a, r);
  const alpha = -q.xi / sinI;
  const cotI = cosI / sinI;
  const b2 = q.eta + a * a * cosI * cosI - q.xi * q.xi * cotI * cotI;
  return { alpha, beta: Math.sqrt(Math.max(0.0, b2)), rPh: r };
}

/** Rayon critique b_c(psi) de l'ombre de Kerr (en G M / c²) à l'azimut psi dans le plan du ciel
 *  (psi = 0 : côté rétrograde +alpha ; psi = pi : côté prograde −alpha). Exactement 3√3 pour a* = 0. */
function kerrShadowRadius(aStar, incRad, psi) {
  const a = kerrClampA(aStar);
  if (a < 1e-6) return KERR_SHADOW_SCHW;
  const sinI = Math.abs(Math.sin(incRad));
  if (sinI < 1e-6) return kerrFaceOnShadowRadius(a);
  const targetPsi = Math.atan2(Math.abs(Math.sin(psi)), Math.cos(psi));
  const rng = kerrShadowRadiusRange(a, incRad);
  const r1 = rng[0], r2 = rng[1];
  if (targetPsi <= 1e-12) { const p = kerrShadowAtR(a, incRad, r2); return Math.hypot(p.alpha, p.beta); }
  if (targetPsi >= Math.PI - 1e-12) { const p = kerrShadowAtR(a, incRad, r1); return Math.hypot(p.alpha, p.beta); }
  let lo = r1, hi = r2;
  for (let it = 0; it < 60; it++) {
    const m = 0.5 * (lo + hi);
    const p = kerrShadowAtR(a, incRad, m);
    if (Math.atan2(p.beta, p.alpha) > targetPsi) lo = m; else hi = m;
  }
  const p = kerrShadowAtR(a, incRad, 0.5 * (lo + hi));
  return Math.hypot(p.alpha, p.beta);
}

/** Bornes exactes du contour d'ombre de Kerr (Bardeen 1973) en G M / c² :
 *  alphaMin (< 0, prograde), alphaMax (> 0, rétrograde), betaMax, width, height, shift. */
function kerrShadowBounds(aStar, incRad) {
  const a = kerrClampA(aStar);
  if (a < 1e-6) {
    return {
      alphaMin: -KERR_SHADOW_SCHW,
      alphaMax: KERR_SHADOW_SCHW,
      betaMax: KERR_SHADOW_SCHW,
      width: 2 * KERR_SHADOW_SCHW,
      height: 2 * KERR_SHADOW_SCHW,
      shift: 0,
    };
  }
  const sinI = Math.abs(Math.sin(incRad));
  if (sinI < 1e-6) {
    const rf = kerrFaceOnShadowRadius(a);
    return { alphaMin: -rf, alphaMax: rf, betaMax: rf, width: 2 * rf, height: 2 * rf, shift: 0 };
  }
  const rng = kerrShadowRadiusRange(a, incRad);
  const r1 = rng[0], r2 = rng[1];
  const alphaMin = kerrShadowAtR(a, incRad, r1).alpha;
  const alphaMax = kerrShadowAtR(a, incRad, r2).alpha;
  let lo = r1, hi = r2;
  for (let it = 0; it < 64; it++) {
    const m1 = lo + (hi - lo) / 3.0;
    const m2 = hi - (hi - lo) / 3.0;
    if (kerrShadowAtR(a, incRad, m1).beta < kerrShadowAtR(a, incRad, m2).beta) lo = m1; else hi = m2;
  }
  const betaMax = kerrShadowAtR(a, incRad, 0.5 * (lo + hi)).beta;
  return {
    alphaMin,
    alphaMax,
    betaMax,
    width: alphaMax - alphaMin,
    height: 2 * betaMax,
    shift: 0.5 * (alphaMin + alphaMax),
  };
}

/** Contour fermé de l'ombre de Kerr (nPoints échantillons uniformes en azimut psi dans [0, 2*pi)). */
function kerrShadowContour(aStar, incRad, nPoints) {
  const n = nPoints || 64, out = [];
  for (let i = 0; i < n; i++) {
    const psi = 2 * Math.PI * i / n;
    const bc = kerrShadowRadius(aStar, incRad, psi);
    out.push({ alpha: bc * Math.cos(psi), beta: bc * Math.sin(psi), psi, bc });
  }
  return out;
}
