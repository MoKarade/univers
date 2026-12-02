#!/usr/bin/env python3
"""Tests unitaires Phase 4 (Lot 4C — Physique & Arbitrage hydrodynamique, 100 % CPU) :
- énergie noire a_Lambda = K_LAMBDA * (x - x_cm) et potentiel U_Lambda dans pipeline/fusion/stabilite_tir.py ;
- cohérence de K_LAMBDA avec pipeline/constantes/univers.json ;
- croissance linéaire D(z=99) avec rayonnement Ω_r, repli CAMB/EH et Malmquist log-normal dans pipeline/contraint/ ;
- fonctions d'analyse et de comparaison de pipeline/arbitres/comparer_gizmo_gaz.py.

Usage : python -B pipeline/fusion/test_phase4_physique.py
"""
import sys as _sys
_sys.stdout.reconfigure(encoding='utf-8')
import json
import math
import os
import sys
import warnings

import numpy as np

ICI = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(ICI))
sys.path.insert(0, ICI)
sys.path.insert(0, os.path.join(ROOT, 'pipeline', 'contraint'))
sys.path.insert(0, os.path.join(ROOT, 'pipeline', 'arbitres'))

import stabilite_tir as st
import gaz_physique as gp
import cosmo_lineaire as cl
import exporter_genetic as eg
import cf4_wiener as cw
import comparer_gizmo_gaz as cgg

ECHECS = []


def verifie(ok: bool, quoi: str) -> None:
    print(('PASSE  ' if ok else 'ÉCHEC  ') + quoi)
    if not ok:
        ECHECS.append(quoi)


def test_stabilite_tir_energie_noire() -> None:
    # 1. K_LAMBDA lu depuis pipeline/constantes/univers.json
    uni = json.load(open(os.path.join(ROOT, 'pipeline', 'constantes', 'univers.json'), encoding='utf-8'))
    k_json = float(uni['cosmologie']['K_lambda'])
    verifie(abs(st.K_LAMBDA - k_json) < 1e-12 and abs(st.charger_k_lambda() - k_json) < 1e-12,
            f'stabilite_tir.K_LAMBDA ({st.K_LAMBDA}) == univers.json ({k_json})')

    # 2. Valeur exacte de a_Lambda = K_LAMBDA * (x - x_cm) et invariance par translation globale
    pos = np.array([[10.0, 0.0, 0.0], [-10.0, 0.0, 0.0], [0.0, 20.0, -5.0]], dtype=np.float64)
    m = np.array([2.0e11, 2.0e11, 1.0e11], dtype=np.float64)
    cm = np.sum(pos * m[:, None], axis=0) / np.sum(m)
    a_lam = st.acceleration_energie_noire(pos, m, k_lambda=st.K_LAMBDA, xp=np)
    attendu = st.K_LAMBDA * (pos - cm)
    verifie(np.allclose(a_lam, attendu, rtol=1e-12, atol=1e-15),
            'acceleration_energie_noire : a_Λ = K_Λ (x - x_cm) exact')

    # Invariance par translation et somme des forces nulle (conservation de l'impulsion)
    a_shift = st.acceleration_energie_noire(pos + np.array([123.0, -45.0, 67.0]), m, k_lambda=st.K_LAMBDA, xp=np)
    verifie(np.allclose(a_shift, a_lam, rtol=1e-12, atol=1e-15),
            'acceleration_energie_noire invariante par translation globale')
    f_tot = np.sum(m[:, None] * a_lam, axis=0)
    verifie(float(np.linalg.norm(f_tot)) < 1e-10 * float(m.sum()),
            'somme des forces d’énergie noire nulle (impulsion du centre de masse conservée)')

    # 3. Cohérence gradient du potentiel : -dU_Λ/dx_i = m_i a_Λ,i (différences finies)
    eps = 1e-5
    u0 = st.energie_potentielle_energie_noire(pos, m, k_lambda=st.K_LAMBDA, xp=np)
    p_plus = pos.copy(); p_plus[0, 0] += eps
    p_minus = pos.copy(); p_minus[0, 0] -= eps
    f_num = -(st.energie_potentielle_energie_noire(p_plus, m, st.K_LAMBDA, np)
              - st.energie_potentielle_energie_noire(p_minus, m, st.K_LAMBDA, np)) / (2 * eps)
    verifie(abs(f_num / (m[0] * a_lam[0, 0]) - 1.0) < 1e-8 and u0 < 0.0,
            'potentiel U_Λ = -½ K_Λ Σ m_i |x_i - x_cm|² cohérent avec -∇U_Λ = m a_Λ')

    # 4. Option --sans-lambda (k_lambda = 0)
    a_zero = st.acceleration_energie_noire(pos, m, k_lambda=0.0, xp=np)
    u_zero = st.energie_potentielle_energie_noire(pos, m, k_lambda=0.0, xp=np)
    verifie(np.all(a_zero == 0.0) and u_zero == 0.0,
            'mode --sans-lambda (k_lambda = 0) : accélération et potentiel nuls')


def test_contraint_cosmo_et_malmquist() -> None:
    d_sans = cl.facteur_croissance(99.0, cl.PLANCK18, avec_rayonnement=False)
    d_avec = eg.croissance(99.0)
    verifie(abs(d_avec / d_sans - 1.0) > 0.015 and abs(d_avec / d_sans - 1.0) < 0.025,
            f'D(z=99)/D(0) avec Ω_r = {d_avec:.6f} vs sans Ω_r = {d_sans:.6f} ({100 * (d_avec / d_sans - 1):+.2f} %)')
    verifie(abs(cl.omega_r(cl.PLANCK18_BASE) - 4.1837e-5 / (0.674 ** 2)) / cl.omega_r(cl.PLANCK18_BASE) < 1e-3,
            'omega_r(PLANCK18_BASE) cohérent avec natif/src/cosmologie.h (4,1837e-5 / h²)')

    with warnings.catch_warnings(record=True) as w:
        warnings.simplefilter('always')
        sp = cl.Spectre(methode='auto', avertir=True)
    if cl.camb_disponible():
        verifie(sp.methode == 'camb' and sp.avertissement is None, 'Spectre utilise CAMB quand disponible')
    else:
        verifie(sp.methode == 'eisenstein_hu' and sp.avertissement == cl.AVERTISSEMENT_EH and len(w) >= 1,
                'Spectre sans CAMB : repli Eisenstein-Hu avec avertissement explicite (~5 %)')

    d = np.array([20.0, 80.0])
    edm = np.array([0.2, 0.35])
    delta = (math.log(10.0) / 5.0) * edm
    d_ln = cw.corriger_malmquist(d, edm, mode='lognormal')
    d_hm = cw.corriger_malmquist(d, edm, mode='homogene')
    verifie(np.allclose(d_ln, d * np.exp(3.0 * delta ** 2)) and np.allclose(d_hm, d * np.exp(3.5 * delta ** 2)),
            'cf4_wiener.corriger_malmquist : modes lognormal (exp(3 Δ²)) et homogene (exp(3,5 Δ²))')


def test_comparer_gizmo_gaz() -> None:
    # Test de la conversion température GIZMO et des profils radiaux + gravité directe sur un mini-système
    u_test = np.array([2.0e5 / gp.K_PAR_U])
    T_conv = cgg.temperature_gizmo_k(u_test, ne=None)
    verifie(abs(T_conv[0] - 2.0e5) / 2.0e5 < 1e-12, 'temperature_gizmo_k retrouve T = 2e5 K exactement')

    # Gravité directe : loi de Newton 1/r² entre 2 masses
    pos2 = np.array([[0.0, 0.0, 0.0], [10.0, 0.0, 0.0]])
    m2 = np.array([1.0e10, 2.0e10])
    eps2 = np.array([0.0, 0.0])
    acc2, phi2 = cgg.gravite_directe(pos2, m2, eps2)
    a0_attendu = cgg.G * m2[1] / 100.0
    verifie(abs(acc2[0, 0] - a0_attendu) / a0_attendu < 1e-12 and abs(m2[0] * acc2[0, 0] + m2[1] * acc2[1, 0]) < 1e-12,
            'gravite_directe : force newtonienne et 3e loi exactes')

    # Profils radiaux & comparaison synthétique
    rng = np.random.default_rng(7)
    R = rng.uniform(0.5, 12.0, 200)
    phi = rng.uniform(0, 2 * math.pi, 200)
    pg = np.stack([R * np.cos(phi), R * np.sin(phi), rng.normal(0, 0.2, 200)], axis=1)
    vg = np.stack([-150.0 * np.sin(phi), 150.0 * np.cos(phi), np.zeros(200)], axis=1)
    mg = np.full(200, 1.0e7)
    rhog = np.full(200, 1.0e7)
    Tg = np.full(200, 1.0e4)
    profs = cgg.profils_radiaux(pg, vg, mg, rhog, Tg)
    verifie(len(profs) == len(cgg.ANNEAUX) and sum(a['n'] for a in profs) == 200
            and abs(profs[2]['vphi_med_kms'] - 150.0) < 1e-6,
            'comparer_gizmo_gaz.profils_radiaux : partition exacte par anneaux et v_phi')

    # Vérification du plancher EOS
    u_bas = np.array([10.0, 10.0])
    rho_test = np.array([1.0e5, 1.0e8])  # faible densité (plancher 1e4 K) vs haute densité (> 0,1 cm^-3, EOS 4/3)
    u_pl = cgg.plancher_u(u_bas, rho_test, avec_eos=True)
    verifie(abs(u_pl[0] - cgg.U_PLANCHER) < 1e-9 and u_pl[1] > cgg.U_PLANCHER,
            'comparer_gizmo_gaz.plancher_u : 10^4 K à basse densité, EOS Schaye & Dalla Vecchia au-dessus du seuil')


if __name__ == '__main__':
    test_stabilite_tir_energie_noire()
    test_contraint_cosmo_et_malmquist()
    test_comparer_gizmo_gaz()
    if ECHECS:
        sys.exit(f'{len(ECHECS)} échec(s)')
    print('tout passe')
