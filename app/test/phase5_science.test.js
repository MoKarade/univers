/* Contrôle Phase 5 — Science 2026 côté Web :
   - 20_physics.js : CPL w(a) = w0 + wa(1-a), garde-fou futur a > 1, platitude stricte Ωk = 0,
     COSMO_PRESETS (Planck 2018, DESI DR2, SH0ES, ACT DR6), horizonExitGyr dynamique (Krauss & Scherrer ~100 Ga) ;
   - 25_future.js : SAWALA_2025 (~50 % sur 10 Ga, < 2 % sous 5 Ga), PASSE_CONTRAINT_V17 & passeContraintAt ;
   - 27_lens.js : ombre critique exacte de Kerr (Bardeen 1973 : 3√3 pour a*=0, D-shape pour a*=0.9, constantes EHT). */
const { loadUnivers } = require('./_load');

const {
  PLANCK, COSMO_PRESETS, CPL_FUTURE_WARNING, HORIZON_REF_MPC,
  omegaRFor, flatOL, buildCosmo, cosmoAt, horizonExitGyr,
  SAWALA_2025, PASSE_CONTRAINT_V17, passeContraintAt,
  KERR_SHADOW_SCHW, KERR_OBJECTS, knownKerrParams,
  kerrHorizon, kerrIsco, kerrShadowRadius, kerrShadowBounds, kerrShadowContour,
} = loadUnivers({
  gen: ['data.js'],
  src: ['20_physics.js', '25_future.js', '27_lens.js'],
});

let fail = 0;
const check = (cond, msg) => {
  console.log((cond ? 'OK    ' : 'ÉCHEC ') + msg);
  if (!cond) fail++;
};

console.log('--- 1. Cosmologie 2026 (20_physics.js)');
const cPlanck = buildCosmo(PLANCK);
check(
  Math.abs(cPlanck.Ok) === 0 && Math.abs(PLANCK.Om + PLANCK.OL + omegaRFor(PLANCK.H0) - 1) < 1e-15,
  `PLANCK strictement plat : Ωk = ${cPlanck.Ok}, Ωm+ΩΛ+Ωr = ${(PLANCK.Om + PLANCK.OL + omegaRFor(PLANCK.H0)).toFixed(15)}`
);
check(
  !cPlanck.hasDynamicDe && cPlanck.cplWarning === null && !cPlanck.cplFutureExtrapolation(2.0),
  'PLANCK (wa = 0) : pas de drapeau CPL ni d’avertissement d’extrapolation future'
);

const ids = COSMO_PRESETS.map(p => p.id);
check(
  ids.includes('planck18') && ids.includes('desi_dr2') && ids.includes('shoes') && ids.includes('act_dr6') &&
  COSMO_PRESETS.every(p => p.source && p.status && p.label && p.shortLabel && Math.abs(buildCosmo(p.par).Ok) === 0),
  `COSMO_PRESETS (${ids.join(', ')}) : tous strictement plats (Ωk = 0) avec source et statut`
);

const pDesi = COSMO_PRESETS.find(p => p.id === 'desi_dr2');
const pShoes = COSMO_PRESETS.find(p => p.id === 'shoes');
const pAct = COSMO_PRESETS.find(p => p.id === 'act_dr6');
check(
  pDesi.par.w === -0.80 && pDesi.par.wa === -0.72 && pShoes.par.H0 === 73.04 && pAct.par.H0 === 68.43,
  'Valeurs publiées exactes : DESI DR2 (w0=-0.80, wa=-0.72), SH0ES (H0=73.04), ACT DR6 (H0=68.43)'
);

const cDesi = buildCosmo(pDesi.par);
const desiNow = cosmoAt(cDesi, 0);
const desiPast = cosmoAt(cDesi, -5);
const desiFut = cosmoAt(cDesi, 10);
/* Vérification directe de la formule CPL exacte dans le passé (a < 1) : a^(-3(1+w0+wa)) exp(-3 wa (1-a)) */
const aTest = 0.5;
const expectedDeHalf = Math.pow(aTest, -3 * (1 + (-0.80) + (-0.72))) * Math.exp(-3 * (-0.72) * (1 - aTest));
check(
  Math.abs(cDesi.deFactor(aTest) / expectedDeHalf - 1) < 1e-12,
  `CPL exact à a = 0,5 : ρ_de(0.5)/ρ_de(1) = ${cDesi.deFactor(aTest).toFixed(6)} (attendu ${expectedDeHalf.toFixed(6)})`
);
/* Vérification du garde-fou futur a > 1 : w figé à w0, raccord continu en a = 1, avertissement exposé */
const expectedDeFut = Math.pow(2.0, -3 * (1 + (-0.80)));
check(
  cDesi.hasDynamicDe && cDesi.cplWarning === CPL_FUTURE_WARNING &&
  cDesi.cplFutureExtrapolation(2.0) && !cDesi.cplFutureExtrapolation(0.5) &&
  Math.abs(cDesi.wAt(0.5) - (-0.80 - 0.72 * 0.5)) < 1e-12 &&
  Math.abs(cDesi.wAt(2.0) - (-0.80)) < 1e-12 &&
  Math.abs(cDesi.deFactor(2.0) / expectedDeFut - 1) < 1e-12 &&
  desiFut.cplExtrapolated === true && desiPast.cplExtrapolated === false &&
  Math.abs(desiNow.a - 1) < 1e-8 && Number.isFinite(cDesi.age) && cDesi.age > 13.0 && cDesi.age < 14.5,
  `DESI DR2 : âge ${cDesi.age.toFixed(3)} Ga, garde-fou futur a > 1 (w figé à w0=-0.80) et avertissement actifs`
);

/* Rétrocompatibilité quand wa est omis ou OL omis */
const cNoOl = buildCosmo({ H0: 67.4, Om: 0.315, w: -1 });
check(
  cNoOl.Ok === 0 && Math.abs(cNoOl.age - cPlanck.age) < 1e-12,
  'buildCosmo sans OL ni wa : plat par défaut (Ωk = 0) et rétrocompatible avec PLANCK'
);

/* Horizon cosmologique dynamique horizonExitGyr(C, distMpc) */
const cShoes = buildCosmo(pShoes.par);
const cAct = buildCosmo(pAct.par);
const cNoDe = buildCosmo({ H0: 67.4, Om: 0.315, OL: 0, w: -1 });
const cCrunch = buildCosmo({ H0: 67.4, Om: 3, OL: 0, w: -1 });
const cRip = buildCosmo({ H0: 67.4, Om: 0.315, OL: 0.685, w: -1.5 });
const tExitPlanck = horizonExitGyr(cPlanck);
const tExitShoes = horizonExitGyr(cShoes);
const tExitDesi = horizonExitGyr(cDesi);
const tExitAct = horizonExitGyr(cAct);
const tExitRip = horizonExitGyr(cRip);
const tExitNoDe = horizonExitGyr(cNoDe);
const tExitCrunch = horizonExitGyr(cCrunch);
check(
  Number.isFinite(tExitPlanck) && tExitPlanck > 90 && tExitPlanck < 115 &&
  Math.abs(cosmoAt(cPlanck, tExitPlanck).chiEH - HORIZON_REF_MPC) / HORIZON_REF_MPC < 1e-2,
  `horizonExitGyr(Planck, ${HORIZON_REF_MPC} Mpc) = +${tExitPlanck.toFixed(1)} Ga (cohérent Krauss & Scherrer 2007 ~100 Ga)`
);
check(
  tExitRip > 0 && tExitRip < tExitShoes && tExitShoes < tExitAct && tExitAct < tExitPlanck && tExitPlanck < tExitDesi,
  `ordre physique horizonExitGyr : Big Rip (+${tExitRip.toFixed(1)}) < SH0ES (+${tExitShoes.toFixed(1)}) < ACT (+${tExitAct.toFixed(1)}) < Planck (+${tExitPlanck.toFixed(1)}) < DESI DR2 (+${tExitDesi.toFixed(1)} Ga)`
);
check(
  tExitNoDe === null && tExitCrunch === null,
  'horizonExitGyr : null sans énergie noire (ΩΛ=0) et en Big Crunch'
);
const tExitNear = horizonExitGyr(cPlanck, 3.6);
const tExitFar = horizonExitGyr(cPlanck, 100);
check(
  tExitFar < tExitPlanck && tExitPlanck < tExitNear,
  `horizonExitGyr décroît avec la distance : 100 Mpc (+${tExitFar.toFixed(1)}) < 16,5 Mpc (+${tExitPlanck.toFixed(1)}) < 3,6 Mpc (+${tExitNear.toFixed(1)} Ga)`
);

console.log('\n--- 2. Sawala 2025 & Passé contraint v17 (25_future.js)');
check(
  SAWALA_2025.prob10Gyr === 0.5 && SAWALA_2025.prob5Gyr === 0.02 &&
  /50\s*%/.test(SAWALA_2025.probLabel) && /Sawala/.test(SAWALA_2025.source) &&
  /Nuage|LMC/.test(SAWALA_2025.roleLmcM33) && /M33|Triangle/.test(SAWALA_2025.roleLmcM33),
  `SAWALA_2025 : ${SAWALA_2025.probLabel} (${SAWALA_2025.source})`
);
const p0 = passeContraintAt(-13.2456);
const pMid = passeContraintAt(-6.0);
const pNow = passeContraintAt(0.0);
check(
  PASSE_CONTRAINT_V17.points.length >= 10 &&
  /modèle/i.test(PASSE_CONTRAINT_V17.status) && /HESTIA|CLUES/.test(PASSE_CONTRAINT_V17.status) &&
  Math.abs(p0.sepKpc - 271.6) < 0.2 && Math.abs(pNow.sepKpc - 1028.4) < 0.2 &&
  pMid.sepKpc > 1180 && pMid.sepKpc < 1230 && pMid.m1 > p0.m1 && pNow.m1 > pMid.m1,
  `PASSE_CONTRAINT_V17 : ${PASSE_CONTRAINT_V17.points.length} points (−13,25 → 0 Ga), sep(−6 Ga)=${pMid.sepKpc.toFixed(1)} kpc, statut modèle explicite`
);

console.log('\n--- 3. Ombre critique de Kerr — Bardeen 1973 (27_lens.js)');
const bSchw = kerrShadowRadius(0, Math.PI / 2, 0.7);
const bndSchw = kerrShadowBounds(0, Math.PI / 2);
check(
  Math.abs(bSchw - KERR_SHADOW_SCHW) < 1e-12 &&
  Math.abs(bndSchw.alphaMin + KERR_SHADOW_SCHW) < 1e-12 &&
  Math.abs(bndSchw.alphaMax - KERR_SHADOW_SCHW) < 1e-12 &&
  Math.abs(bndSchw.betaMax - KERR_SHADOW_SCHW) < 1e-12 &&
  bndSchw.shift === 0,
  `Kerr a* = 0 : se réduit exactement à 3√3 = ${bSchw.toFixed(12)} (Schwarzschild)`
);

const bnd90 = kerrShadowBounds(0.9, Math.PI / 2);
const rPro90 = kerrShadowRadius(0.9, Math.PI / 2, Math.PI);
const rRet90 = kerrShadowRadius(0.9, Math.PI / 2, 0);
const contour90 = kerrShadowContour(0.9, Math.PI / 2, 64);
/* À a* = 0,9 et i = 90° : bord prograde fortement aplati (|alphaMin| < 4 < alphaMax > 6,5), décalage > 1,5 M */
check(
  bnd90.alphaMin < 0 && Math.abs(bnd90.alphaMin) < 4.0 &&
  bnd90.alphaMax > 6.5 && bnd90.shift > 1.5 &&
  Math.abs(rPro90 - Math.abs(bnd90.alphaMin)) < 1e-6 &&
  Math.abs(rRet90 - bnd90.alphaMax) < 1e-6 &&
  Math.abs(bnd90.betaMax - KERR_SHADOW_SCHW) < 0.05 &&
  contour90.length === 64,
  `Kerr a* = 0,9 (i = 90°, forme en D) : α_min=${bnd90.alphaMin.toFixed(3)}, α_max=+${bnd90.alphaMax.toFixed(3)}, β_max=${bnd90.betaMax.toFixed(3)}, décalage=+${bnd90.shift.toFixed(3)} M`
);

const bFace = kerrShadowBounds(0.9, 0);
check(
  Math.abs(bFace.alphaMin + bFace.alphaMax) < 1e-12 && Math.abs(bFace.alphaMax - bFace.betaMax) < 1e-12 &&
  bFace.betaMax < KERR_SHADOW_SCHW && bFace.betaMax > 4.5,
  `Kerr a* = 0,9 vu par le pôle (i = 0°) : cercle exact de rayon ${bFace.betaMax.toFixed(4)} M (< 3√3)`
);

const m87 = knownKerrParams('M87*');
const sgra = knownKerrParams('Sgr A*');
const unk = knownKerrParams('Gaia BH1');
check(
  m87.constrained && m87.aStar === 0.90 && /EHT/.test(m87.source) &&
  sgra.constrained && sgra.aStar === 0.50 && /EHT/.test(sgra.source) &&
  !unk.constrained && unk.aStar === 0.0 &&
  Math.abs(kerrHorizon(0) - 2) < 1e-12 && Math.abs(kerrIsco(0) - 6) < 1e-12 && kerrIsco(0.998, true) < 1.3,
  `KERR_OBJECTS (M87*, Sgr A*, Cygnus X-1) + repli a*=0 si non contraint + horizon/ISCO exacts`
);

console.log(fail ? `\n${fail} échec(s)` : '\nPhase 5 science Web : tout est vert');
process.exit(fail ? 1 : 0);
