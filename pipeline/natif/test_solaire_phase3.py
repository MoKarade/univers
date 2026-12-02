#!/usr/bin/env python3
"""Tests unitaires Lot 1 (Phase 3 — Visibilité Système solaire & précision horaire).

Vérifie :
1. Conservation de la magnitude totale M1 des comètes (et repli documenté 99,0 si absente) dans asteroides_jpl.py ;
2. Support propre des orbites ouvertes (e >= 1 : parabole de Barker et hyperbole) et des trois objets interstellaires
   confirmés (1I/'Oumuamua, 2I/Borisov, 3I/ATLAS) dans le format UNIVAST1 sans casser l'existant ;
3. Présence du survol de (486958) Arrokoth (2019-01-01 05:33 UTC) pour New Horizons dans sondes.py ;
4. Diagnostic et nettoyage des noms de lunes dans lunes_toutes.py ;
5. Cohérence des garde-fous C++ (kMax = 512, horloge TDB-UTC sur phys::Suivi et astéroïdes GPU).

Usage : python -B pipeline/natif/test_solaire_phase3.py
"""
import json
import math
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import asteroides_jpl as aj  # noqa: E402
import lunes_toutes as lt    # noqa: E402
import sondes                # noqa: E402


FIELDS_COM = ['pdes', 'name', 'a', 'e', 'i', 'om', 'w', 'ma', 'epoch', 'M1', 'q', 'tp', 'prefix']
FIELDS_AST = ['pdes', 'name', 'a', 'e', 'i', 'om', 'w', 'ma', 'epoch', 'H']

# Éléments réels issus du JPL Small-Body Database (relevés dans sbdb_asteroides.json / sbdb_cometes.json).
ROW_OUMUAMUA = [
    '2017 U1', "'Oumuamua", '-1.27234500742808', '1.201133796102373',
    '122.7417062847286', '24.59690955523242', '241.8105360304898',
    '51.1576197938249', '2458080.5', '22.08',
]
ROW_BORISOV = [
    '2019 Q4', 'Borisov', '-0.8514922551937886', '3.356475782676596',
    '44.05264247909138', '308.1477292269942', '209.1236864378081',
    '34.4294703072178', '2458853.5', '13.8', '2.006520878500843', '2458826.052845906059', 'C',
]
ROW_ATLAS_3I = [
    '2025 N1', 'ATLAS', '-0.2638835217034532', '6.123467394525528',
    '175.2403121571192', '323.0251782090054', '128.7969426041922',
    '2636.10924225336', '2461340.5', '11.8', '1.351998619400212', '2460977.941795880909', 'C',
]


def test_cometes_m1_et_repli():
    """M1 (col 9) est conservée pour les comètes quand présente, sinon repli documenté MAG_INCONNUE = 99,0."""
    rows = [
        ['1P', 'Halley', '17.834', '0.967', '162.26', '58.42', '111.33', '38.38', '2449400.5', '5.5', '0.586', '2446467.4', 'P'],
        ['2P', 'Encke', '2.215', '0.848', '11.78', '334.57', '186.54', '0.0', '2460240.5', None, '0.336', '2460240.5', 'P'],
        ['3D', 'Biela', '3.53', '0.751', '13.2', '250.0', '221.0', '10.0', '2400000.5', '7.1', '0.88', '2400000.5', 'D'],
    ]
    el, names, ecartes = aj.elements(rows, comet=True, fields=FIELDS_COM)
    assert ecartes == 1, f'comète disparue (D) non écartée : {ecartes}'
    assert names == ['Halley~1P~c', 'Encke~2P~c'], names
    assert math.isclose(el[7][0], 5.5, abs_tol=1e-9), f'M1 Halley perdue : {el[7][0]}'
    assert math.isnan(el[7][1]), f'M1 absente devrait être NaN avant sérialisation : {el[7][1]}'

    cols = aj.colonnes_univast1(*el, epoch=2461200.5)
    assert len(cols) == 10
    assert math.isclose(cols[9][0], 5.5, abs_tol=1e-6)
    assert cols[9][1] == aj.MAG_INCONNUE == 99.0

    # Si le jeu réel JPL SBDB est présent dans C:\tmp\natif\jpl, vérifier sur les vraies données.
    jpl_com = r'C:\tmp\natif\jpl\sbdb_cometes.json'
    if os.path.exists(jpl_com):
        with open(jpl_com, encoding='utf-8') as f:
            obj = json.load(f)
        el_real, names_real, _ = aj.elements(obj['data'], comet=True, fields=obj.get('fields'))
        m1_finies = int(np.sum(np.isfinite(el_real[7])))
        assert m1_finies >= 1500, f'trop peu de comètes avec M1 réelle : {m1_finies}'
        assert 'Borisov~2I~c' in names_real, '2I/Borisov absent du jeu SBDB réel'
        assert 'ATLAS~3I~c' in names_real, '3I/ATLAS absent du jeu SBDB réel'


def test_orbites_ouvertes_et_interstellaires():
    """Orbites paraboliques (e = 1, Barker) et hyperboliques (1I/'Oumuamua, 2I/Borisov, 3I/ATLAS) en UNIVAST1."""
    epoch = 2461200.5
    # 1. 1I/'Oumuamua (issu de sbdb_asteroides.json, e = 1,201)
    el_a, names_a, ec_a = aj.elements([ROW_OUMUAMUA], comet=False, fields=FIELDS_AST, inclure_ouvertes=True)
    assert ec_a == 0 and names_a == ["'Oumuamua~1I~c"], (ec_a, names_a)
    cols_a = aj.colonnes_univast1(*el_a, epoch=epoch)
    c32_a = [c.astype(np.float32) for c in cols_a]
    assert math.isclose(float(c32_a[9][0]), 22.08, abs_tol=1e-3)
    # Périhélie de 1I/'Oumuamua : q = |a| * (e - 1) = 0,255912 UA, atteint à tp = ep - ma_rad / n.
    a1, e1 = 1.27234500742808, 1.201133796102373
    n1 = aj.K_GAUSS / (a1 ** 1.5)
    tp1 = 2458080.5 - math.radians(51.1576197938249) / n1
    r_peri1 = float(np.linalg.norm(aj.position_conique(c32_a, 0, tp1, epoch)))
    assert abs(r_peri1 - a1 * (e1 - 1.0)) < 1e-4, f'périhélie 1I faux : {r_peri1}'

    # 2. 2I/Borisov, 3I/ATLAS, une parabole exacte (e = 1,0) et une quasi-parabole (e = 1,0001)
    row_par = ['2026 P1', 'TestPar', None, '1.0', '0.0', '0.0', '0.0', None, str(epoch), '10.0', '1.5', str(epoch), 'C']
    row_qpar = ['2026 Q1', 'TestQPar', '-10000.0', '1.0001', '15.0', '40.0', '90.0', '0.0', str(epoch), None, '1.0', str(epoch), 'C']
    el_c, names_c, ec_c = aj.elements([ROW_BORISOV, ROW_ATLAS_3I, row_par, row_qpar], comet=True, fields=FIELDS_COM, inclure_ouvertes=True)
    assert ec_c == 0
    assert names_c == ['Borisov~2I~c', 'ATLAS~3I~c', 'TestPar~2026 P1~c', 'TestQPar~2026 Q1~c'], names_c
    cols_c = aj.colonnes_univast1(*el_c, epoch=epoch)
    c32_c = [c.astype(np.float32) for c in cols_c]

    # Vérifier M1 conservées
    assert math.isclose(float(c32_c[9][0]), 13.8, abs_tol=1e-3)
    assert math.isclose(float(c32_c[9][1]), 11.8, abs_tol=1e-3)
    assert math.isclose(float(c32_c[9][2]), 10.0, abs_tol=1e-3)
    assert float(c32_c[9][3]) == aj.MAG_INCONNUE

    # Vérifier 2I/Borisov au périhélie et 100 jours après (r = |a| (e cosh H - 1))
    tp_2i = 2458826.052845906059
    r_2i_peri = float(np.linalg.norm(aj.position_conique(c32_c, 0, tp_2i, epoch)))
    assert abs(r_2i_peri - 2.0065208785) < 2e-4, f'périhélie 2I faux : {r_2i_peri}'
    p_2i_100 = aj.position_conique(c32_c, 0, tp_2i + 100.0, epoch)
    assert float(np.linalg.norm(p_2i_100)) > 2.5, '2I ne s éloigne pas après le périhélie'

    # Vérifier 3I/ATLAS au périhélie et 200 jours après
    tp_3i = 2460977.941795880909
    r_3i_peri = float(np.linalg.norm(aj.position_conique(c32_c, 1, tp_3i, epoch)))
    assert abs(r_3i_peri - 1.3519986194) < 2e-4, f'périhélie 3I faux : {r_3i_peri}'
    # Comparaison float32 vs float64 à +200 jours après périhélie
    p32 = aj.position_conique(c32_c, 1, tp_3i + 200.0, epoch)
    p64 = aj.position_conique(cols_c, 1, tp_3i + 200.0, epoch)
    assert float(np.linalg.norm(p32 - p64)) < 1e-3, f'écart float32/float64 3I trop grand : {np.linalg.norm(p32 - p64)}'

    # Vérifier parabole exacte (i=0, om=0, w=0, q=1,5) : au périhélie (1,5, 0, 0) ; à D=1 -> (0, 3,0, 0)
    p_par0 = aj.position_conique(c32_c, 2, epoch, epoch)
    assert np.allclose(p_par0, [1.5, 0.0, 0.0], atol=1e-5), p_par0
    # D = 1 => M = D + D³/3 = 4/3 => dt = (4/3) / n
    n_par = aj.K_GAUSS / math.sqrt(2.0 * 1.5 ** 3)
    p_par1 = aj.position_conique(c32_c, 2, epoch + (4.0 / 3.0) / n_par, epoch)
    assert np.allclose(p_par1, [0.0, 3.0, 0.0], atol=1e-4), p_par1
    # Symétrie avant périhélie (D = -1 => (0, -3,0, 0))
    p_parm1 = aj.position_conique(c32_c, 2, epoch - (4.0 / 3.0) / n_par, epoch)
    assert np.allclose(p_parm1, [0.0, -3.0, 0.0], atol=1e-4), p_parm1

    # Vérifier quasi-parabole encodée proprement en e = 1,0 sans perte float32
    assert float(c32_c[6][3]) == 1.0
    r_qpar0 = float(np.linalg.norm(aj.position_conique(c32_c, 3, epoch, epoch)))
    assert abs(r_qpar0 - 1.0) < 1e-5, r_qpar0


def test_arrokoth_new_horizons():
    """Le survol de (486958) Arrokoth (2019-01-01 05:33 UTC, JJ 2458484,73) figure dans sondes.SURVOLS."""
    nh = sondes.SURVOLS['New Horizons']
    assert len(nh) >= 3, f'New Horizons doit avoir Jupiter, Pluton et Arrokoth : {nh}'
    jd_arrokoth_exact = 2458484.5 + (5.0 + 33.0 / 60.0 + 22.0 / 3600.0) / 24.0
    assert any(abs(jd - jd_arrokoth_exact) < 0.05 for jd in nh), f'Arrokoth absent de New Horizons : {nh}'


def test_lunes_toutes_regex_et_diagnostic():
    """Regex aa_summaries.txt nettoie 'Body: DAPHNIS (635)' et liste les noyaux NAIF complémentaires."""
    sample = '  Body: DAPHNIS (635) w.r.t. SATURN (699)\n  Bodies: CORDELIA (706) w.r.t. URANUS BARYCENTER (7)\n'
    parsed = {int(b): a.strip() for a, b in re.findall(r'^\s*(?:Bodies:|Body:)?\s*([^()\n]+?) \((\d+)\) w\.r\.t', sample, re.M)}
    assert parsed == {635: 'DAPHNIS', 706: 'CORDELIA'}, parsed
    assert 'sat393_daphnis.bsp' in lt.NOYAUX_NAIF_COMPLEMENTS
    assert 'ura184_part-1.bsp' in lt.NOYAUX_NAIF_COMPLEMENTS
    assert 'nep098_part-1.bsp' in lt.NOYAUX_NAIF_COMPLEMENTS
    nasa_dir = r'C:\tmp\natif\nasa'
    if os.path.isdir(nasa_dir):
        diag = lt.diagnostiquer_manquantes(nasa_dir)
        assert 65304 in diag['types_non_lus'], f'sat480.bsp (type 17, 65304) attendu dans types_non_lus : {diag}'


def test_garde_fous_cpp():
    """Vérifie la cohérence des corrections C++ (kMax=512, horloge TDB-UTC, mode Ceintures repères)."""
    pp = open(os.path.join(ROOT, 'natif', 'src', 'points_planetes.h'), encoding='utf-8').read()
    assert 'kMax = 512' in pp, 'PlanetPoints::kMax doit valoir 512'

    sim = open(os.path.join(ROOT, 'natif', 'src', 'simulation.h'), encoding='utf-8').read()
    assert 'jdTdbOf(' in sim and 'suivi_->aller(jdTdb)' in sim, 'suivi_->aller doit recevoir jdTdb (correction saut 69,184 s)'

    fen = open(os.path.join(ROOT, 'natif', 'src', 'fenetre.cpp'), encoding='utf-8').read()
    assert 'Sim::jdTdbOf(sim.years) - asteroids.epochJd' in fen, 'asteroids.draw doit utiliser jdTdbOf (correction saut 69,184 s)'

    pan = open(os.path.join(ROOT, 'natif', 'src', 'interface_panneau.h'), encoding='utf-8').read()
    assert 'Ceintures repères (repère amplifié)' in pan, 'bascule Ceintures repères absente de interface_panneau.h'


if __name__ == '__main__':
    for fn in (
        test_cometes_m1_et_repli,
        test_orbites_ouvertes_et_interstellaires,
        test_arrokoth_new_horizons,
        test_lunes_toutes_regex_et_diagnostic,
        test_garde_fous_cpp,
    ):
        fn()
        print(f'PASSE  {fn.__name__}')
    print('PASSE')
