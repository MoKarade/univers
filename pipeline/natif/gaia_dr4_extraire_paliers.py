#!/usr/bin/env python3
"""Extrait des tables TSV/JSON propres et sourcées depuis les Parquet Gaia DR4 (Palier 1 & Palier 2).

Toutes les grandeurs proviennent exclusivement des fichiers officiels Gaia DR4 (ESA, 2 décembre 2026)
préalablement contrôlés par `_MD5SUM.txt`, avec distinction stricte `mesuré` / `candidat`.

Usages :
  python pipeline/natif/gaia_dr4_extraire_paliers.py --palier 1
  python pipeline/natif/gaia_dr4_extraire_paliers.py --palier 2
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import datetime as dt
import json
import math
import os
import re
import sys

import numpy as np
import pyarrow as pa
import pyarrow.parquet as pq

if hasattr(sys.stdout, 'reconfigure'):
    sys.stdout.reconfigure(encoding='utf-8')

ICI = os.path.dirname(os.path.abspath(__file__))
RACINE = os.path.normpath(os.path.join(ICI, '..', '..'))
PC_DIR = os.environ.get('UNIVERS_PC_DIR', '').strip() or os.path.join(RACINE, 'donnees', 'pc')
DEFAUT_CACHE_DR4 = r'C:\tmp\natif\gaia_dr4'

_RE_LENS_COORD = re.compile(r'DR4Gaia(\d{2})(\d{2})(\d{2}(?:\.\d+)?)([+-]\d{2})(\d{2})(\d{2}(?:\.\d+)?)')


def _lister_parquets(dossier: str) -> list[str]:
    out = []
    if not os.path.isdir(dossier):
        return out
    for root, _, files in os.walk(dossier):
        for fn in sorted(files):
            if fn.endswith('.parquet'):
                out.append(os.path.join(root, fn))
    return sorted(out)


def _lire_parquets(dossier: str, colonnes: list[str] | None = None, max_workers: int = 8) -> pa.Table:
    fichiers = _lister_parquets(dossier)
    if not fichiers:
        raise FileNotFoundError(f'Aucun .parquet dans {dossier}')

    def _lire_un(fp: str) -> pa.Table:
        if colonnes is None:
            return pq.read_table(fp)
        dispo = set(pq.read_schema(fp).names)
        cols = [c for c in colonnes if c in dispo]
        return pq.read_table(fp, columns=cols)

    if len(fichiers) == 1:
        return _lire_un(fichiers[0])
    with cf.ThreadPoolExecutor(max_workers=max_workers) as ex:
        tables = list(ex.map(_lire_un, fichiers))
    return pa.concat_tables(tables, promote_options='default')


def _compter_parquets(dossier: str) -> tuple[int, int]:
    fichiers = _lister_parquets(dossier)
    total = 0
    for fp in fichiers:
        total += pq.read_metadata(fp).num_rows
    return len(fichiers), total


def _parse_dr4gaia_coord(nom: str) -> tuple[float, float] | None:
    m = _RE_LENS_COORD.search(nom or '')
    if not m:
        return None
    hh, mm, ss = float(m.group(1)), float(m.group(2)), float(m.group(3))
    dd_s, dm, ds = m.group(4), float(m.group(5)), float(m.group(6))
    sgn = -1.0 if dd_s.startswith('-') else 1.0
    dd = abs(float(dd_s))
    ra_deg = (hh + mm / 60.0 + ss / 3600.0) * 15.0
    dec_deg = sgn * (dd + dm / 60.0 + ds / 3600.0)
    return ra_deg, dec_deg


def _fmt(v, fmt_str: str = '.6f') -> str:
    if v is None:
        return ''
    if isinstance(v, float) and not math.isfinite(v):
        return ''
    return format(v, fmt_str)


def _clean_txt(s: str | None) -> str:
    if not s:
        return ''
    return str(s).replace('\t', ' ').replace('\r', ' ').replace('\n', ' ').strip()


def _ecrire_tsv(chemin: str, commentaires: list[str], entete: list[str], lignes: list[list[str]]) -> None:
    os.makedirs(os.path.dirname(chemin), exist_ok=True)
    tmp = chemin + '.tmp'
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        for c in commentaires:
            f.write('# ' + c + '\n')
        f.write('\t'.join(entete) + '\n')
        for row in lignes:
            f.write('\t'.join(row) + '\n')
    os.replace(tmp, chemin)


def _ecrire_json(chemin: str, obj: dict) -> None:
    os.makedirs(os.path.dirname(chemin), exist_ok=True)
    tmp = chemin + '.tmp'
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(obj, f, ensure_ascii=False, indent=2)
    os.replace(tmp, chemin)


def extraire_palier1(cache_dir: str = DEFAUT_CACHE_DR4, pc_dir: str = PC_DIR) -> dict:
    p1 = os.path.join(cache_dir, 'palier1')
    p2 = os.path.join(cache_dir, 'palier2')

    # 1. Étoiles proches (NearestStarsDynamics) + Étoiles brillantes (BrightSourceAstrometry)
    tb_proches = _lire_parquets(os.path.join(p1, 'etoiles_proches'), [
        'source_id', 'designation', 'common_name', 'simbad', 'gliese', 'sptype',
        'ra', 'dec', 'parallax', 'parallax_error', 'distance_pc', 'rv_spect', 'mass', 'radius', 'teff', 'g_mag',
    ])
    tb_brill = _lire_parquets(os.path.join(p1, 'etoiles_brillantes'), [
        'source_id', 'designation', 'ra', 'dec', 'parallax', 'parallax_error', 'ruwe',
    ])

    coords_by_sid: dict[int, tuple[float, float, float]] = {}
    lignes_proches: list[list[str]] = []
    for row in tb_proches.to_pylist():
        sid = int(row['source_id'])
        ra, dec = float(row['ra']), float(row['dec'])
        dist_pc = row.get('distance_pc')
        if (dist_pc is None or not math.isfinite(dist_pc)) and row.get('parallax') and row['parallax'] > 0:
            dist_pc = 1000.0 / float(row['parallax'])
        if dist_pc and math.isfinite(dist_pc):
            coords_by_sid[sid] = (ra, dec, float(dist_pc))
        nom = _clean_txt(row.get('common_name') or row.get('simbad') or row.get('gliese') or row.get('designation'))
        lignes_proches.append([
            str(sid), nom, _clean_txt(row.get('gliese')), _clean_txt(row.get('sptype')),
            _fmt(ra, '.6f'), _fmt(dec, '.6f'), _fmt(dist_pc, '.4f'),
            _fmt(row.get('rv_spect'), '.3f'), _fmt(row.get('mass'), '.3f'),
            _fmt(row.get('teff'), '.1f'), 'mesuré', 'Gaia DR4 NearestStarsDynamics (ESA 2026)',
        ])

    n_proches_only = len(lignes_proches)
    for row in tb_brill.to_pylist():
        sid = int(row['source_id'])
        if sid in coords_by_sid:
            continue
        ra, dec = float(row['ra']), float(row['dec'])
        plx = row.get('parallax')
        dist_pc = (1000.0 / float(plx)) if (plx and math.isfinite(plx) and plx > 0) else None
        if dist_pc:
            coords_by_sid[sid] = (ra, dec, float(dist_pc))
        lignes_proches.append([
            str(sid), _clean_txt(row.get('designation')), '', '',
            _fmt(ra, '.6f'), _fmt(dec, '.6f'), _fmt(dist_pc, '.4f'),
            '', '', '', 'mesuré', 'Gaia DR4 BrightSourceAstrometry (ESA 2026)',
        ])

    _ecrire_tsv(
        os.path.join(pc_dir, 'gaia_dr4_etoiles_proches.tsv'),
        ['Étoiles proches et brillantes Gaia DR4 (ESA, 2 décembre 2026), époque J2017.5.'],
        ['source_id', 'name', 'gliese', 'sptype', 'ra_deg', 'dec_deg', 'dist_pc', 'rv_kms', 'mass_sun', 'teff_k', 'status', 'source'],
        lignes_proches,
    )

    # 2. Orbites multiples NSS + Masses NSS + Compagnons compacts (coordonnées via NSS/NSS2B/proches)
    tb_mult = _lire_parquets(os.path.join(p1, 'nss_multiples'), [
        'source_id', 'solution_type', 'ra', 'dec', 'parallax', 'period', 'eccentricity',
        'inclination', 'semi_major_axis', 'significance',
    ])
    mult_by_sid: dict[int, dict] = {}
    for row in tb_mult.to_pylist():
        sid = int(row['source_id'])
        mult_by_sid[sid] = row
        ra, dec, plx = row.get('ra'), row.get('dec'), row.get('parallax')
        if ra is not None and dec is not None and plx and plx > 0 and sid not in coords_by_sid:
            coords_by_sid[sid] = (float(ra), float(dec), 1000.0 / float(plx))

    # Optionnel : si Palier 2 NssTwoBodyOrbit déjà présent, enrichit encore plus les coordonnées d'exoplanètes/masses
    nss2_dir = os.path.join(p2, 'nss_twobody')
    twobody_by_sid: dict[int, dict] = {}
    if os.path.isdir(nss2_dir) and _lister_parquets(nss2_dir):
        tb_2b = _lire_parquets(nss2_dir, [
            'source_id', 'solution_type', 'ra', 'dec', 'parallax', 'period', 'eccentricity',
            'inclination', 'semi_major_axis_ortho', 'significance',
        ])
        for row in tb_2b.to_pylist():
            sid = int(row['source_id'])
            if sid not in twobody_by_sid:
                twobody_by_sid[sid] = row
            ra, dec, plx = row.get('ra'), row.get('dec'), row.get('parallax')
            if ra is not None and dec is not None and plx and plx > 0 and sid not in coords_by_sid:
                coords_by_sid[sid] = (float(ra), float(dec), 1000.0 / float(plx))

    tb_masses = _lire_parquets(os.path.join(p1, 'nss_masses'), [
        'source_id', 'm1', 'm2', 'm2_lower', 'm2_upper', 'fluxratio', 'combination_method',
        'flag', 'exoplanet_candidate_hrd_proba',
    ])
    masses_by_sid: dict[int, dict] = {}
    for row in tb_masses.to_pylist():
        sid = int(row['source_id'])
        if sid not in masses_by_sid:
            masses_by_sid[sid] = row

    tb_varic = _lire_parquets(os.path.join(p1, 'vari_compact'), [
        'source_id', 'period', 'model_mean_g', 'mod_min_mass_ratio', 'alpha',
    ])
    varic_rows = tb_varic.to_pylist()
    varic_by_sid = {int(r['source_id']): r for r in varic_rows}

    # Sélection des compagnons compacts / multiples remarquables avec coordonnées 3D connues
    comp_cands: list[tuple[float, list[str]]] = []
    for sid, mrow in masses_by_sid.items():
        if sid not in coords_by_sid:
            continue
        m2 = mrow.get('m2')
        m1 = mrow.get('m1')
        fr = mrow.get('fluxratio')
        vc = varic_by_sid.get(sid)
        orb = twobody_by_sid.get(sid) or mult_by_sid.get(sid) or {}
        if vc is None and not (m2 is not None and math.isfinite(m2) and m2 >= 1.4 and (fr is None or fr < 0.05)):
            if sid not in mult_by_sid:
                continue
        ra, dec, dist_pc = coords_by_sid[sid]
        score = float(m2 or 0.0) + (100.0 if vc else 0.0) + (10.0 if sid in mult_by_sid else 0.0)
        per = vc.get('period') if vc else orb.get('period')
        kind = 'compagnon compact (ellipsoïdal)' if vc else ('compagnon sombre massif (NSS)' if (m2 and m2 >= 1.4) else 'système multiple (NSS)')
        comp_cands.append((score, [
            str(sid), f'Gaia DR4 {sid}', kind,
            _fmt(ra, '.6f'), _fmt(dec, '.6f'), _fmt(dist_pc, '.2f'),
            _fmt(m1, '.3f'), _fmt(m2, '.3f'), _fmt(per, '.4f'),
            'candidat' if vc else 'mesuré',
            'Gaia DR4 NssMasses/NssMultipleOrbits/VariCompactCompanion (ESA 2026)',
        ]))
    comp_cands.sort(key=lambda x: -x[0])
    lignes_comp = [row for _, row in comp_cands[:1500]]
    _ecrire_tsv(
        os.path.join(pc_dir, 'gaia_dr4_compagnons_compacts.tsv'),
        ['Compagnons compacts et systèmes multiples Gaia DR4 avec position 3D mesurée (ESA, 2 déc. 2026).'],
        ['source_id', 'name', 'kind', 'ra_deg', 'dec_deg', 'dist_pc', 'm1_sun', 'm2_sun', 'period_d', 'status', 'source'],
        lignes_comp,
    )

    # 3. Exoplanètes Gaia DR4 (GaiaExoplanetCandidates)
    tb_exo = _lire_parquets(os.path.join(p1, 'exoplanetes'))
    n_exo_raw = tb_exo.num_rows
    exo_conf = 0
    exo_cand = 0
    exo_spurious = 0
    lignes_exo: list[list[str]] = []
    for row in tb_exo.to_pylist():
        sid = int(row['source_id'])
        comm = _clean_txt(row.get('comments'))
        if 'SPURIOUS' in comm.upper():
            exo_spurious += 1
            continue
        conf_id = _clean_txt(row.get('gaia_confirmed_id'))
        cand_id = _clean_txt(row.get('gaia_candidate_id'))
        known = _clean_txt(row.get('known_system'))
        nom = conf_id or known or cand_id or f'Gaia DR4 {sid}'
        statut = 'mesuré' if conf_id or known else 'candidat'
        if statut == 'mesuré':
            exo_conf += 1
        else:
            exo_cand += 1
        ra, dec, dist_pc = coords_by_sid.get(sid, (math.nan, math.nan, math.nan))
        orb = twobody_by_sid.get(sid) or mult_by_sid.get(sid) or {}
        mrow = masses_by_sid.get(sid, {})
        m2_mjup = (float(mrow['m2']) * 1047.3486) if (mrow.get('m2') and math.isfinite(mrow['m2'])) else None
        lignes_exo.append([
            str(sid), nom, known, statut,
            _fmt(ra, '.6f'), _fmt(dec, '.6f'), _fmt(dist_pc, '.2f'),
            _fmt(orb.get('period'), '.4f'), _fmt(orb.get('eccentricity'), '.4f'),
            _fmt(m2_mjup, '.2f'), _clean_txt(row.get('solution_type')),
            f"Gaia DR4 GaiaExoplanetCandidates ({_clean_txt(row.get('origin')) or 'ESA 2026'})",
        ])

    _ecrire_tsv(
        os.path.join(pc_dir, 'gaia_dr4_exoplanetes.tsv'),
        [f'Exoplanètes confirmées et candidates Gaia DR4 (ESA, 2 déc. 2026) — {exo_spurious} entrées SPURIOUS écartées.'],
        ['source_id', 'name', 'known_system', 'status', 'ra_deg', 'dec_deg', 'dist_pc', 'period_d', 'eccentricity', 'm2_mjup', 'solution_type', 'source'],
        lignes_exo,
    )

    # 4. Lentilles gravitationnelles fortes (GravLensCombination + GravLensRedshift)
    tb_lens_z = _lire_parquets(os.path.join(p1, 'gravlens_z'), [
        'source_id', 'redshift_qsoc', 'redshift_qsoc_prob', 'redshift_ugc', 'gmag_qsoc',
    ])
    z_by_sid: dict[int, tuple[float, float | None, str]] = {}
    for row in tb_lens_z.to_pylist():
        sid = int(row['source_id'])
        zq = row.get('redshift_qsoc')
        zu = row.get('redshift_ugc')
        prob = row.get('redshift_qsoc_prob')
        if zq is not None and math.isfinite(zq) and zq > 0:
            z_by_sid[sid] = (float(zq), float(prob) if prob is not None and math.isfinite(prob) else None, 'qsoc')
        elif zu is not None and math.isfinite(zu) and zu > 0:
            z_by_sid[sid] = (float(zu), None, 'ugc')

    tb_lens = _lire_parquets(os.path.join(p1, 'gravlens_comb'), [
        'name', 'lens_source_id', 'flag', 'n_components', 'chi2r', 'gof',
    ])
    n_lens_total = tb_lens.num_rows
    n_lens_z_total = tb_lens_z.num_rows
    lens_ranked: list[tuple[tuple[int, int, float], list[str]]] = []
    for row in tb_lens.to_pylist():
        nom = _clean_txt(row.get('name'))
        coord = _parse_dr4gaia_coord(nom)
        if not coord:
            continue
        sid = int(row['lens_source_id'])
        ncomp = int(row.get('n_components') or 0)
        if ncomp < 2:
            continue
        z_info = z_by_sid.get(sid)
        z_val = z_info[0] if z_info else math.nan
        z_prob = z_info[1] if z_info else None
        chi2r = row.get('chi2r')
        has_z = 1 if z_info else 0
        # Priorité : systèmes avec redshift mesuré/spectro + >= 3 composantes + faible chi2r
        prio = (has_z, min(ncomp, 6), -(float(chi2r) if chi2r and math.isfinite(chi2r) else 1e9))
        lens_ranked.append((prio, [
            str(sid), nom, _fmt(coord[0], '.6f'), _fmt(coord[1], '.6f'),
            str(ncomp), _fmt(z_val, '.4f'), _fmt(z_prob, '.3f'),
            _fmt(chi2r, '.2f'), 'candidat (système à images multiples)',
            'Gaia DR4 GravLensCombination + GravLensRedshift (ESA 2026)',
        ]))
    lens_ranked.sort(key=lambda x: x[0], reverse=True)
    lignes_lens = [row for _, row in lens_ranked[:3000]]
    _ecrire_tsv(
        os.path.join(pc_dir, 'gaia_dr4_lentilles_fortes.tsv'),
        [f'Systèmes candidats de lentilles gravitationnelles fortes Gaia DR4 (top {len(lignes_lens)} sur {n_lens_total} combinaisons).'],
        ['source_id', 'name', 'ra_deg', 'dec_deg', 'n_components', 'redshift', 'z_prob', 'chi2r', 'status', 'source'],
        lignes_lens,
    )

    # 5. M31 / M33 Members
    tb_m31 = _lire_parquets(os.path.join(p1, 'm31_m33'), [
        'probability_m31', 'probability_m33', 'v_r', 'teff_gspphot',
    ])
    p31 = tb_m31['probability_m31'].to_numpy(zero_copy_only=False)
    p33 = tb_m31['probability_m33'].to_numpy(zero_copy_only=False)
    vr = tb_m31['v_r'].to_numpy(zero_copy_only=False)
    teff = tb_m31['teff_gspphot'].to_numpy(zero_copy_only=False)
    m31_mask = np.isfinite(p31) & (p31 > 0.5)
    m33_mask = np.isfinite(p33) & (p33 > 0.5)
    resume_m31 = {
        'source': 'Gaia DR4 Performance_verification/M31M33Members (ESA, 2 déc. 2026)',
        'total_lignes': int(tb_m31.num_rows),
        'membres_m31_p50': int(m31_mask.sum()),
        'membres_m33_p50': int(m33_mask.sum()),
        'vr_m31_mediane_kms': round(float(np.nanmedian(vr[m31_mask])), 2) if m31_mask.any() else None,
        'vr_m33_mediane_kms': round(float(np.nanmedian(vr[m33_mask])), 2) if m33_mask.any() else None,
        'teff_valides': int(np.isfinite(teff).sum()),
    }
    _ecrire_json(os.path.join(pc_dir, 'gaia_dr4_m31_m33_resume.json'), resume_m31)

    # 6. Comptages des autres jeux Palier 1 (lunes d'astéroïdes, extinction, transits, SSO)
    _, n_sat_det = _compter_parquets(os.path.join(p1, 'sat_detections'))
    _, n_sat_mod = _compter_parquets(os.path.join(p1, 'sat_modele'))
    _, n_ext = _compter_parquets(os.path.join(p1, 'extinction'))
    _, n_transit = _compter_parquets(os.path.join(p1, 'vari_transit'))
    _, n_sso = _compter_parquets(os.path.join(p1, 'sso_source'))

    manifeste = _charger_manifeste(pc_dir)
    manifeste.update({
        'release': 'Gaia DR4 (ESA)',
        'date_publication': '2026-12-02',
        'maj_locale': dt.datetime.now(dt.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
        'palier1': {
            'etoiles_proches': int(n_proches_only),
            'etoiles_brillantes': int(tb_brill.num_rows),
            'exoplanetes_brutes': int(n_exo_raw),
            'exoplanetes_confirmees': int(exo_conf),
            'exoplanetes_candidates': int(exo_cand),
            'exoplanetes_spurious_ecartees': int(exo_spurious),
            'm31_m33_total': int(tb_m31.num_rows),
            'm31_membres_p50': resume_m31['membres_m31_p50'],
            'm33_membres_p50': resume_m31['membres_m33_p50'],
            'satellites_asteroides_detections': int(n_sat_det),
            'satellites_asteroides_modeles': int(n_sat_mod),
            'extinction_cellules_healpix': int(n_ext),
            'lentilles_fortes_combinaisons': int(n_lens_total),
            'lentilles_fortes_redshifts': int(n_lens_z_total),
            'lentilles_fortes_exportees': len(lignes_lens),
            'nss_masses': int(tb_masses.num_rows),
            'nss_multiples': int(tb_mult.num_rows),
            'vari_compact_compagnons': len(varic_rows),
            'compagnons_exportes': len(lignes_comp),
            'vari_transits_planetaires': int(n_transit),
            'sso_sources': int(n_sso),
        },
    })
    _ecrire_json(os.path.join(pc_dir, 'gaia_dr4_manifeste.json'), manifeste)
    return manifeste


def _charger_manifeste(pc_dir: str) -> dict:
    p = os.path.join(pc_dir, 'gaia_dr4_manifeste.json')
    if os.path.exists(p):
        with open(p, encoding='utf-8') as f:
            return json.load(f)
    return {}


def extraire_palier2(cache_dir: str = DEFAUT_CACHE_DR4, pc_dir: str = PC_DIR) -> dict:
    p1 = os.path.join(cache_dir, 'palier1')
    p2 = os.path.join(cache_dir, 'palier2')

    # 1. LMC / SMC Members
    tb_lmc = _lire_parquets(os.path.join(p2, 'lmc_smc'), [
        'source_id', 'probability_lmc', 'probability_smc', 'v_r', 'parallax',
    ])
    plmc = tb_lmc['probability_lmc'].to_numpy(zero_copy_only=False)
    psmc = tb_lmc['probability_smc'].to_numpy(zero_copy_only=False)
    vr = tb_lmc['v_r'].to_numpy(zero_copy_only=False)
    lmc_m = np.isfinite(plmc) & (plmc > 0.5)
    smc_m = np.isfinite(psmc) & (psmc > 0.5)
    vr_lmc = vr[lmc_m]
    vr_smc = vr[smc_m]
    vr_lmc_ok = vr_lmc[np.isfinite(vr_lmc)]
    vr_smc_ok = vr_smc[np.isfinite(vr_smc)]
    resume_lmc = {
        'source': 'Gaia DR4 Performance_verification/LmcSmcMembers (ESA, 2 déc. 2026)',
        'total_lignes': int(tb_lmc.num_rows),
        'membres_lmc_p50': int(lmc_m.sum()),
        'membres_smc_p50': int(smc_m.sum()),
        'vr_lmc_mediane_kms': round(float(np.median(vr_lmc_ok)), 2) if len(vr_lmc_ok) else None,
        'vr_smc_mediane_kms': round(float(np.median(vr_smc_ok)), 2) if len(vr_smc_ok) else None,
    }
    _ecrire_json(os.path.join(pc_dir, 'gaia_dr4_lmc_smc_resume.json'), resume_lmc)

    # 2. Binaires remarquables (NssTwoBodyOrbit + NssMasses)
    masses_by_sid: dict[int, dict] = {}
    if os.path.isdir(os.path.join(p1, 'nss_masses')):
        tb_m = _lire_parquets(os.path.join(p1, 'nss_masses'), ['source_id', 'm1', 'm2', 'fluxratio'])
        for r in tb_m.to_pylist():
            sid = int(r['source_id'])
            if sid not in masses_by_sid:
                masses_by_sid[sid] = r

    tb_2b = _lire_parquets(os.path.join(p2, 'nss_twobody'), [
        'source_id', 'solution_type', 'ra', 'dec', 'parallax', 'period', 'eccentricity',
        'inclination', 'semi_major_axis_ortho', 'significance',
    ])
    n_twobody = tb_2b.num_rows
    binaires_cands: list[tuple[tuple[int, float, float], list[str]]] = []
    for r in tb_2b.to_pylist():
        ra, dec, plx = r.get('ra'), r.get('dec'), r.get('parallax')
        sig = r.get('significance')
        if ra is None or dec is None or not plx or not math.isfinite(plx) or plx <= 0:
            continue
        dist_pc = 1000.0 / float(plx)
        if dist_pc > 250.0 and int(r['source_id']) not in masses_by_sid:
            continue
        sid = int(r['source_id'])
        mr = masses_by_sid.get(sid, {})
        has_m = 1 if (mr.get('m1') is not None or mr.get('m2') is not None) else 0
        sig_v = float(sig) if sig is not None and math.isfinite(sig) else 0.0
        binaires_cands.append(((has_m, -dist_pc, sig_v), [
            str(sid), f'Gaia DR4 {sid}', _clean_txt(r.get('solution_type')),
            _fmt(ra, '.6f'), _fmt(dec, '.6f'), _fmt(dist_pc, '.2f'),
            _fmt(r.get('period'), '.4f'), _fmt(r.get('eccentricity'), '.4f'),
            _fmt(r.get('inclination'), '.2f'), _fmt(mr.get('m1'), '.3f'), _fmt(mr.get('m2'), '.3f'),
            'mesuré', 'Gaia DR4 NssTwoBodyOrbit + NssMasses (ESA 2026)',
        ]))
    binaires_cands.sort(key=lambda x: x[0], reverse=True)
    lignes_bin = [row for _, row in binaires_cands[:2000]]
    _ecrire_tsv(
        os.path.join(pc_dir, 'gaia_dr4_binaires_remarquables.tsv'),
        [f'Systèmes binaires astrométriques/spectroscopiques proches Gaia DR4 (top {len(lignes_bin)} sur {n_twobody} orbites).'],
        ['source_id', 'name', 'solution_type', 'ra_deg', 'dec_deg', 'dist_pc', 'period_d', 'eccentricity', 'inclination_deg', 'm1_sun', 'm2_sun', 'status', 'source'],
        lignes_bin,
    )

    _, n_rv_total = _compter_parquets(os.path.join(p2, 'gaia_rv'))
    manifeste = _charger_manifeste(pc_dir)
    manifeste['maj_locale'] = dt.datetime.now(dt.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
    manifeste['palier2'] = {
        'gaia_source_with_rv': int(n_rv_total),
        'lmc_smc_total': resume_lmc['total_lignes'],
        'lmc_membres_p50': resume_lmc['membres_lmc_p50'],
        'smc_membres_p50': resume_lmc['membres_smc_p50'],
        'nss_twobody_orbits': int(n_twobody),
        'binaires_exportees': len(lignes_bin),
    }
    _ecrire_json(os.path.join(pc_dir, 'gaia_dr4_manifeste.json'), manifeste)
    return manifeste


def main() -> None:
    ap = argparse.ArgumentParser(description='Extraction TSV/JSON Gaia DR4 Paliers 1 & 2')
    ap.add_argument('--palier', type=int, choices=[1, 2], required=True)
    ap.add_argument('--cache', default=DEFAUT_CACHE_DR4)
    ap.add_argument('--pc-dir', default=PC_DIR)
    args = ap.parse_args()
    if args.palier == 1:
        res = extraire_palier1(args.cache, args.pc_dir)
    else:
        res = extraire_palier2(args.cache, args.pc_dir)
    print(json.dumps(res, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
