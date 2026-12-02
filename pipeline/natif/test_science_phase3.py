#!/usr/bin/env python3
"""Tests unitaires Phase 3 (Science 2025–2026) :
- repère CMB Planck 2018 (galaxies_complet.py & build_openngc.py) remplaçant Yahil 1977 ;
- harmonisation H0 Cosmicflows-4 (74,6 -> 67,4 km/s/Mpc) dans galaxies_cf4.py ;
- constantes cosmologiques (univers.json, constantes_univers.h) ;
- compatibilité NumPy 2.x (np.trapezoid) dans pipeline/quantique/proton_pdf.py ;
- cohérence des catalogues natifs BlackCAT, étoiles frôleuses (Bailer-Jones 2022) et fiches Sawala 2025.

Usage : python pipeline/natif/test_science_phase3.py
"""
import sys as _sys
_sys.stdout.reconfigure(encoding='utf-8')
import json
import math
import os
import sys
import numpy as np

ICI = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(ICI))
sys.path.insert(0, ICI)
sys.path.insert(0, os.path.join(ROOT, 'pipeline', 'sources'))
sys.path.insert(0, os.path.join(ROOT, 'pipeline', 'quantique'))

import galaxies_complet as gc
import build_openngc as ngc
import galaxies_cf4 as cf4
import proton_pdf as ppdf

ECHECS = []


def verifie(ok: bool, quoi: str) -> None:
    print(('PASSE  ' if ok else 'ÉCHEC  ') + quoi)
    if not ok:
        ECHECS.append(quoi)


def test_cmb_dipole() -> None:
    # Paramètres exacts du dipôle CMB Planck 2018 (A&A 641, A1, table 3)
    verifie(abs(gc.CMB_V_KMS - 369.82) < 1e-9 and abs(gc.CMB_L_DEG - 264.021) < 1e-9 and abs(gc.CMB_B_DEG - 48.253) < 1e-9,
            'dipôle CMB Planck 2018 : 369,82 km/s vers l=264,021°, b=48,253°')
    verifie(abs(float(np.linalg.norm(gc.CMB_VEL_GAL)) - 369.82) < 1e-9,
            'norme du vecteur vitesse CMB galactique == 369,82 km/s')
    verifie(np.allclose(gc.CMB_VEL_GAL, np.array(ngc.CMB_VEL_GAL), atol=1e-12),
            'galaxies_complet.py et build_openngc.py partagent exactement le même dipôle CMB')

    # Direction exacte de l'apex CMB en équatorial (inverse de EQ_GAL, orthogonale)
    u_apex_gal = gc.CMB_VEL_GAL / gc.CMB_V_KMS
    u_apex_eq = u_apex_gal @ gc.EQ_GAL      # EQ_GAL.T @ u_apex_gal = (u_apex_gal @ EQ_GAL)
    u_anti_eq = -u_apex_eq
    # Direction orthogonale à l'apex CMB
    ortho_gal = np.cross(u_apex_gal, np.array([0.0, 0.0, 1.0]))
    ortho_gal /= np.linalg.norm(ortho_gal)
    u_ortho_eq = ortho_gal @ gc.EQ_GAL

    # Vers l'apex CMB : le Soleil s'approche de la galaxie -> décalage héliocentrique bleui -> z_CMB > z_helio
    z_in = np.array([0.01, 0.01, 0.01])
    z_out = gc.z_vers_cmb(np.stack([u_apex_eq, u_anti_eq, u_ortho_eq]), z_in)
    beta = gc.CMB_V_KMS / gc.CKMS
    attendu_apex = (1.0 + 0.01) * math.sqrt((1.0 + beta) / (1.0 - beta)) - 1.0
    attendu_anti = (1.0 + 0.01) * math.sqrt((1.0 - beta) / (1.0 + beta)) - 1.0
    attendu_ortho = (1.0 + 0.01) / math.sqrt(1.0 - beta * beta) - 1.0
    verifie(abs(z_out[0] - attendu_apex) < 1e-12 and z_out[0] > 0.01 + 0.0012,
            f'apex CMB : z_CMB={z_out[0]:.7f} > z_helio (exact Doppler relativiste)')
    verifie(abs(z_out[1] - attendu_anti) < 1e-12 and z_out[1] < 0.01 - 0.0012,
            f'anti-apex CMB : z_CMB={z_out[1]:.7f} < z_helio (exact Doppler relativiste)')
    verifie(abs(z_out[2] - attendu_ortho) < 1e-12,
            'direction orthogonale au dipôle CMB : seul le terme Doppler transverse γ intervient')

    # Cohérence numérique entre galaxies_complet.z_vers_cmb et build_openngc.z_cmb sur un échantillon de directions et de z
    rng = np.random.default_rng(42)
    ras = rng.uniform(0.0, 360.0, 20)
    decs = rng.uniform(-85.0, 85.0, 20)
    zs = rng.uniform(0.003, 2.5, 20)
    u = gc.unitaire(ras, decs)
    z_gc = gc.z_vers_cmb(u, zs)
    z_ngc = np.array([ngc.z_cmb(float(a), float(d), float(z)) for a, d, z in zip(ras, decs, zs)])
    verifie(float(np.max(np.abs(z_gc - z_ngc))) < 1e-12,
            'accord galaxies_complet.z_vers_cmb vs build_openngc.z_cmb (< 1e-12 sur 20 directions)')

    # Contrôle que Yahil 1977 (-79, +296, -36) a bien été retiré des formules actives
    src_gc = open(os.path.join(ICI, 'galaxies_complet.py'), encoding='utf-8').read()
    src_ngc = open(os.path.join(ROOT, 'pipeline', 'sources', 'build_openngc.py'), encoding='utf-8').read()
    verifie('296.0' not in src_gc and '296.0' not in src_ngc,
            'formule Yahil 1977 (-79, +296, -36) retirée de galaxies_complet.py et build_openngc.py')


def test_harmonisation_h0_cf4() -> None:
    verifie(abs(cf4.H0_CF4 - 74.6) < 1e-9 and abs(cf4.H0_PLANCK - 67.4) < 1e-9,
            'échelles CF4 (74,6) et Planck 2018 (67,4) déclarées dans galaxies_cf4.py')
    f = cf4.facteur_h0()
    verifie(abs(f - 74.6 / 67.4) < 1e-12 and 1.10 < f < 1.11,
            f'facteur d’harmonisation H0 = {f:.6f} (+10,68 % : élimine le saut entre CF4 et z)')
    verifie(abs(cf4.distance_cf4_mpc(25.0, h0_cible=74.6) - 1.0) < 1e-12,
            'échelle CF4 brute (--h0 74.6) : DM = 25 -> 1,0 Mpc exact')
    # Continuité à z = 0,05 entre loi de Hubble Planck (H0 = 67,4) et module CF4 (calibré H0 = 74,6)
    z = 0.05
    d_planck = 299792.458 * z / 67.4
    d_cf4_brut = 299792.458 * z / 74.6
    dm_cf4 = 25.0 + 5.0 * math.log10(d_cf4_brut)
    d_harm = cf4.distance_cf4_mpc(dm_cf4, h0_cible=67.4)
    verifie(abs(d_harm / d_planck - 1.0) < 1e-12,
            f'continuité CF4 <-> Hubble Planck à z = 0,05 : {d_harm:.2f} Mpc == {d_planck:.2f} Mpc')
    try:
        cf4.facteur_h0(0.0)
        verifie(False, 'facteur_h0(0) doit lever ValueError')
    except ValueError:
        verifie(True, 'facteur_h0(0) lève bien ValueError')


def test_constantes_et_proton_pdf() -> None:
    uni = json.load(open(os.path.join(ROOT, 'pipeline', 'constantes', 'univers.json'), encoding='utf-8'))
    verifie(uni['cosmologie']['statut'] == 'modèle' and uni['cosmologie']['w0'] == -1.0 and uni['cosmologie']['wa'] == 0.0,
            'univers.json : cosmologie (w0=-1, wa=0) marquée « modèle »')
    h_const = open(os.path.join(ROOT, 'natif', 'physique', 'constantes_univers.h'), encoding='utf-8').read()
    h_cosmo = open(os.path.join(ROOT, 'natif', 'src', 'cosmologie.h'), encoding='utf-8').read()
    verifie('kW0 = -1.0' in h_const and 'kWa = 0.0' in h_const and '../physique/constantes_univers.h' in h_cosmo,
            'constantes_univers.h exporte kW0/kWa et est branché dans cosmologie.h')

    # proton_pdf.py : np.trapezoid (zéro np.trapz) + exactitude de integrales() sur une PDF synthétique analytique
    src_ppdf = open(os.path.join(ROOT, 'pipeline', 'quantique', 'proton_pdf.py'), encoding='utf-8').read()
    verifie('np.trapezoid' in src_ppdf and 'np.trapz(' not in src_ppdf,
            'proton_pdf.py utilise np.trapezoid (compatible NumPy 2.x, sans np.trapz)')
    # f_u(x) = 2 (donc x f_u(x) = 2x), f_d(x) = 1 (x f_d(x) = x), g = 0, mer = 0 sur [1e-5, 1]
    xs = np.geomspace(1e-5, 1.0, 2000)
    xf = {2: 2.0 * xs, -2: np.zeros_like(xs), 1: 1.0 * xs, -1: np.zeros_like(xs), 21: 3.0 * xs * (1.0 - xs)}
    mom, cnt = ppdf.integrales(xs, xf)
    # ∫_0^1 x·(2) dx = 1.0 ; ∫_0^1 2 dx = 2.0 ; ∫_0^1 x·(1) dx = 0.5 ; ∫_0^1 1 dx = 1.0 ; ∫_0^1 3x(1-x) dx = 0.5
    verifie(abs(cnt['u'] - 2.0) < 1e-3 and abs(cnt['d'] - 1.0) < 1e-3
            and abs(mom['uv'] - 1.0) < 1e-3 and abs(mom['dv'] - 0.5) < 1e-3 and abs(mom['g'] - 0.5) < 1e-3,
            f"proton_pdf.integrales : u={cnt['u']:.4f}, d={cnt['d']:.4f}, g_mom={mom['g']:.4f}")


def test_science_2025_2026_natif() -> None:
    bh_src = open(os.path.join(ROOT, 'natif', 'src', 'trous_noirs_catalogue.h'), encoding='utf-8').read()
    requis_bh = ['Gaia BH1', 'Gaia BH2', 'Gaia BH3', 'Cygnus X-1', 'V404 Cygni', 'GRS 1915+105',
                 'A0620-00', 'XTE J1118+480', 'GRO J1655-40', 'LMC X-1', 'LMC X-3', 'M33 X-7', 'GX 339-4',
                 'loadGaiaDr4BlackHoles']
    manquants = [k for k in requis_bh if k not in bh_src]
    verifie(not manquants, f'trous_noirs_catalogue.h : BlackCAT + Gaia DR3 + chargeur DR4 complets (manquants : {manquants})')

    # Vérifie que etoiles_froleuses.h reprend toutes les 42 rencontres fiables de app/gen/data13.js
    s13 = open(os.path.join(ROOT, 'app', 'gen', 'data13.js'), encoding='utf-8').read()
    d13, _ = json.JSONDecoder().raw_decode(s13, s13.index('{"PASSERS":'))
    frol_src = open(os.path.join(ROOT, 'natif', 'src', 'etoiles_froleuses.h'), encoding='utf-8').read()
    noms_manquants = [o['n'] for o in d13['PASSERS'] if f'"{o["n"]}"' not in frol_src]
    verifie(len(d13['PASSERS']) == 42 and not noms_manquants,
            f'etoiles_froleuses.h reprend les {len(d13["PASSERS"])} rencontres fiables de data13.js (manquants : {len(noms_manquants)})')

    fiche_src = open(os.path.join(ROOT, 'natif', 'src', 'interface_fiche.h'), encoding='utf-8').read()
    savoir_src = open(os.path.join(ROOT, 'natif', 'src', 'interface_savoir.h'), encoding='utf-8').read()
    verifie('Sawala et al. 2025' in fiche_src and 'Sawala et al. 2025' in savoir_src and '50 %' in fiche_src and '< 2 %' in fiche_src,
            'Sawala et al. 2025 (~50 % sur 10 Ga, < 2 % sous 5 Ga) présent dans interface_fiche.h et interface_savoir.h')
    verifie('vitesse radiale inconnue (mise à 0 dans le mouvement)' in fiche_src,
            'vitesses radiales manquantes explicitement affichées dans interface_fiche.h')


if __name__ == '__main__':
    test_cmb_dipole()
    test_harmonisation_h0_cf4()
    test_constantes_et_proton_pdf()
    test_science_2025_2026_natif()
    if ECHECS:
        sys.exit(f'{len(ECHECS)} échec(s)')
    print('tout passe')
