#!/usr/bin/env python3
"""Tests unitaires pour pipeline/natif/gaia_dr4_cdn.py (sans réseau ni GPU).

Couvre :
- garde-fou espace disque strict 150 Go ;
- mise en pause jeu/GPU (`pause_carte.txt`) en mode bloquant et non-bloquant ;
- écriture atomique `.tmp` -> `.txt` dans `avancement/gaia_dr4.txt` (8 champs conformes) ;
- correction de point zéro parallaxe (`-17 µas` par défaut, parallaxe brute préservée) et conversion Parquet zstd
  (formats ECSV `.csv.gz` et VOParquet DR4 `.parquet`) avec nouvelles colonnes DR4 ;
- reprise fichier par fichier (Parquet existant ou déjà sur `--drive` -> 0 requête réseau) ;
- bascule multi-miroirs sur TimeoutError / HTTP 503 et backoff exponentiel ;
- rejet d'une somme SHA256/MD5 erronée sans laisser de fichier corrompu ;
- règle de vérité de `--trous-noirs` (aucun fichier écrit si erreur ; extraction VOParquet BhTwoBodyOrbit + TSV 11 colonnes).

Usage : python -B pipeline/natif/test_gaia_dr4.py
"""
from __future__ import annotations

import gzip
import hashlib
import io
import json
import os
import sys
import tempfile
import unittest
import urllib.error
from collections import namedtuple

ICI = os.path.dirname(os.path.abspath(__file__))
if ICI not in sys.path:
    sys.path.insert(0, ICI)

import gaia_dr4_cdn as dr4  # noqa: E402

FakeUsage = namedtuple('FakeUsage', ['total', 'used', 'free'])


class FakeResponse(io.BytesIO):
    def __init__(self, data: bytes, status: int = 200):
        super().__init__(data)
        self.status = status

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()
        return False


def lire_texte(chemin: str) -> str:
    with open(chemin, encoding='utf-8') as f:
        return f.read()


def fabriquer_ecsv_gz(chemin: str) -> bytes:
    ecsv = (
        '# %ECSV 1.0\n'
        '# ---\n'
        '# delimiter: ","\n'
        'source_id,ra,dec,parallax,parallax_error,pmra,pmra_error,pmdec,pmdec_error,'
        'radial_velocity,radial_velocity_error,phot_g_mean_mag,bp_rp,ruwe,'
        'non_single_star,ag_gspphot,ebpminrp_gspphot,extra_col_ignored\n'
        '4318465066420528000,294.82797,14.93167,1.6932,0.0166,-28.317,0.014,-155.221,0.015,'
        '-357.1,0.5,11.231,1.182,1.04,3,0.42,0.21,999\n'
        '4373465352415301632,262.17125,-0.58097,2.092,0.021,-7.70,0.02,-25.85,0.02,'
        'null,null,13.77,1.08,1.12,1,0.65,0.33,888\n'
    ).encode('utf-8')
    buf = io.BytesIO()
    with gzip.GzipFile(fileobj=buf, mode='wb', mtime=0) as gz:
        gz.write(ecsv)
    contenu = buf.getvalue()
    with open(chemin, 'wb') as f:
        f.write(contenu)
    return contenu


def fabriquer_voparquet_dr4(chemin: str) -> bytes:
    import pyarrow as pa
    import pyarrow.parquet as pq

    tb = pa.table({
        'source_id': pa.array([4318465066420528000, 4967649197068254080], type=pa.int64()),
        'ra': pa.array([294.82785, 32.14816], type=pa.float64()),
        'dec': pa.array([14.93092, -37.37585], type=pa.float64()),
        'parallax': pa.array([1.6684, 4.9614], type=pa.float64()),
        'parallax_error': pa.array([0.0122, 0.1139], type=pa.float32()),
        'tentative_parallax_bias': pa.array([-0.0462, -0.0572], type=pa.float32()),
        'radial_velocity': pa.array([-357.1, None], type=pa.float32()),
        'radial_velocity_error': pa.array([0.5, None], type=pa.float32()),
        'ruwe': pa.array([1.04, 1.15], type=pa.float32()),
        'ag': pa.array([0.42, 0.12], type=pa.float32()),
        'ebpminrp': pa.array([0.21, 0.06], type=pa.float32()),
        'col_inutile': pa.array([1, 2], type=pa.int32()),
    })
    pq.write_table(tb, chemin)
    with open(chemin, 'rb') as f:
        return f.read()


def fabriquer_bh_voparquet_bytes() -> bytes:
    import pyarrow as pa
    import pyarrow.parquet as pq

    tb = pa.table({
        'gaia_black_hole_candidate_id': ['Gaia-BHOI-021', 'Gaia-BHOI-029'],
        'gaia_black_hole_name': ['Gaia-BH21', None],
        'confidence_level': [1, 3],
        'refute_reason': [None, 'too large scan angle signal'],
        'source_id': pa.array([4967649197068254080, 1625869323125093888], type=pa.int64()),
        'ra': [32.14816, 238.22331],
        'dec': [-37.37585, 58.46319],
        'parallax': [4.9614, 0.5],
        'parallax_error': [0.1139, 0.05],
        'tentative_parallax_bias': [-0.0572, -0.05],
        'm1': [0.85, 1.0],
        'm2': [10.237, 8.0],
        'm2_lower': [9.510, 6.0],
        'm2_upper': [11.031, 10.0],
        'period': [172.78, 500.0],
        'eccentricity': [0.0297, 0.2],
        'notes': ['', 'refuted'],
    })
    buf = io.BytesIO()
    pq.write_table(tb, buf)
    return buf.getvalue()


class TestGaiaDR4(unittest.TestCase):
    def test_garde_fou_espace_disque_150_go(self):
        go = dr4.OCTETS_PAR_GO
        with tempfile.TemporaryDirectory() as td:
            with self.assertRaises(dr4.EspaceDisqueInsuffisant):
                dr4.verifier_espace_disque(
                    td,
                    min_libre_go=150.0,
                    disk_usage_fn=lambda _: FakeUsage(2000 * go, 1851 * go, int(149.9 * go)),
                )
            libre = dr4.verifier_espace_disque(
                td,
                min_libre_go=150.0,
                disk_usage_fn=lambda _: FakeUsage(2000 * go, 1450 * go, 550 * go),
            )
            self.assertAlmostEqual(libre, 550.0, places=3)

            appels = []

            def opener_interdit(req, timeout):
                appels.append(req.full_url)
                raise AssertionError('ne doit pas appeler le réseau sous 150 Go')

            cfg = dr4.ConfigDR4(
                min_libre_go=150.0,
                pause_fichier=os.path.join(td, 'inexistant_pause.txt'),
                avancement_fichier=os.path.join(td, 'avancement', 'gaia_dr4.txt'),
            )
            with self.assertRaises(dr4.EspaceDisqueInsuffisant):
                dr4.traiter_un_fichier(
                    td,
                    'data/region=000/sector_001/GaiaSource_000_001_001.parquet',
                    'a' * 32,
                    cfg,
                    opener=opener_interdit,
                    disk_usage_fn=lambda _: FakeUsage(2000 * go, 1900 * go, 100 * go),
                )
            self.assertEqual(appels, [])

    def test_pause_carte_non_bloquant_et_bloquant(self):
        with tempfile.TemporaryDirectory() as td:
            pause = os.path.join(td, 'pause_carte.txt')
            av = os.path.join(td, 'avancement', 'gaia_dr4.txt')
            with open(pause, 'w', encoding='utf-8') as f:
                f.write('jeu actif\n')

            cfg = dr4.ConfigDR4(pause_fichier=pause, avancement_fichier=av, bloquer_sur_pause=False)
            with self.assertRaises(dr4.PauseDemandee):
                dr4.attendre_fin_pause(cfg, fait=3, total=10)
            txt = lire_texte(av)
            self.assertIn('etat=en pause\n', txt)
            self.assertIn('fait=3\n', txt)

            cfg_b = dr4.ConfigDR4(pause_fichier=pause, avancement_fichier=av, bloquer_sur_pause=True, pause_poll_s=0.1)
            sleeps = []

            def fake_sleep(dt_s):
                sleeps.append(dt_s)
                if len(sleeps) >= 2 and os.path.exists(pause):
                    os.remove(pause)

            a_pause = dr4.attendre_fin_pause(cfg_b, fait=3, total=10, sleep_fn=fake_sleep)
            self.assertTrue(a_pause)
            self.assertEqual(len(sleeps), 2)
            self.assertIn('etat=en cours\n', lire_texte(av))
            self.assertFalse(dr4.attendre_fin_pause(cfg_b, fait=3, total=10, sleep_fn=fake_sleep))

    def test_atomicite_avancement_gaia_dr4(self):
        with tempfile.TemporaryDirectory() as td:
            av = os.path.join(td, 'avancement', 'gaia_dr4.txt')
            dr4.ecrire_avancement(
                av,
                fait=42,
                total=2813,
                unite='fichiers',
                debut='2026-12-02T12:00:00',
                maj='2026-12-02T12:05:00',
                etat='en cours',
                detail='12 345 678 sources DR4',
            )
            self.assertTrue(os.path.exists(av))
            self.assertFalse(os.path.exists(os.path.join(td, 'avancement', 'gaia_dr4.tmp')))
            lignes = lire_texte(av).splitlines()
            cles = [l.split('=', 1)[0] for l in lignes]
            self.assertEqual(cles, ['nom', 'fait', 'total', 'unite', 'debut', 'maj', 'etat', 'detail'])
            self.assertIn('fait=42', lignes)
            self.assertIn('total=2813', lignes)

            dr4.ecrire_avancement(av, fait=2813, total=2813, etat='terminé', detail='fini')
            self.assertFalse(os.path.exists(os.path.join(td, 'avancement', 'gaia_dr4.tmp')))
            self.assertIn('etat=terminé\n', lire_texte(av))

    def test_zp_parallaxe_et_conversion_ecsv_et_voparquet(self):
        import pyarrow.parquet as pq

        self.assertAlmostEqual(dr4.appliquer_zp_parallaxe(1.0), 1.017, places=6)
        self.assertAlmostEqual(dr4.appliquer_zp_parallaxe(1.0, zp_mas=-0.021), 1.021, places=6)
        self.assertIsNone(dr4.appliquer_zp_parallaxe(None))
        self.assertIsNone(dr4.appliquer_zp_parallaxe(float('nan')))

        with tempfile.TemporaryDirectory() as td:
            # 1. ECSV .csv.gz
            gz_path = os.path.join(td, 'GaiaSource_000001.csv.gz')
            pq_path = os.path.join(td, 'GaiaSource_000001.parquet')
            fabriquer_ecsv_gz(gz_path)
            self.assertEqual(dr4.compter_lignes_commentaire_gz(gz_path), 3)

            n = dr4.convertir_source_en_parquet(gz_path, pq_path, zp_mas=-0.017)
            self.assertEqual(n, 2)
            tb = pq.read_table(pq_path)
            for col in (
                'source_id', 'ra', 'dec', 'parallax', 'parallax_corr',
                'radial_velocity', 'radial_velocity_error', 'ruwe',
                'non_single_star', 'ag_gspphot', 'ebpminrp_gspphot',
            ):
                self.assertIn(col, tb.column_names)
            self.assertNotIn('extra_col_ignored', tb.column_names)
            self.assertAlmostEqual(tb['parallax'].to_pylist()[0], 1.6932, places=4)
            self.assertAlmostEqual(tb['parallax_corr'].to_pylist()[0], 1.6932 + 0.017, places=4)

            # 2. VOParquet DR4 natif (.parquet) avec tentative_parallax_bias
            vo_in = os.path.join(td, 'in_voparquet.parquet')
            vo_out = os.path.join(td, 'out_voparquet.parquet')
            fabriquer_voparquet_dr4(vo_in)
            n2 = dr4.convertir_source_en_parquet(vo_in, vo_out, zp_mas=-0.017, utiliser_zp_dr4_colonne=True)
            self.assertEqual(n2, 2)
            tb2 = pq.read_table(vo_out)
            self.assertNotIn('col_inutile', tb2.column_names)
            self.assertIn('ag', tb2.column_names)
            self.assertIn('ebpminrp', tb2.column_names)
            self.assertAlmostEqual(tb2['parallax'].to_pylist()[0], 1.6684, places=4)
            self.assertAlmostEqual(tb2['parallax_corr'].to_pylist()[0], 1.6684 + 0.0462, places=4)
            self.assertEqual(tb2.schema.metadata[b'gaia_release'], b'DR4')

    def test_reprise_fichiers_existants_et_drive(self):
        with tempfile.TemporaryDirectory() as td:
            deja = os.path.join(td, 'GaiaSource_000_001_001.parquet')
            with open(deja, 'wb') as f:
                f.write(b'PAR1')
            appels = []

            def opener_interdit(req, timeout):
                appels.append(req.full_url)
                raise AssertionError('un fichier existant ne doit pas être retéléchargé')

            cfg = dr4.ConfigDR4(pause_fichier=os.path.join(td, 'non.txt'))
            _, n, _, src = dr4.traiter_un_fichier(
                td, 'data/region=000/sector_001/GaiaSource_000_001_001.parquet', 'a' * 32, cfg, opener=opener_interdit
            )
            self.assertEqual(n, -1)
            self.assertEqual(src, 'cache')
            self.assertEqual(appels, [])

            _, n2, _, src2 = dr4.traiter_un_fichier(
                td,
                'GaiaSource_000002.csv.gz',
                'b' * 64,
                cfg,
                deja_envoyes={'GaiaSource_000002.parquet'},
                opener=opener_interdit,
            )
            self.assertEqual(n2, -1)
            self.assertEqual(src2, 'cache')
            self.assertEqual(appels, [])

    def test_bascule_miroir_sur_timeout_et_503_avec_backoff(self):
        go = dr4.OCTETS_PAR_GO
        with tempfile.TemporaryDirectory() as td:
            src_pq = os.path.join(td, 'modele.parquet')
            contenu = fabriquer_voparquet_dr4(src_pq)
            md5 = hashlib.md5(contenu).hexdigest()

            visites = []

            def opener_bascule(req, timeout):
                url = req.full_url
                visites.append(url)
                if 'miroir1' in url:
                    raise TimeoutError('delai depasse')
                if 'miroir2' in url:
                    raise urllib.error.HTTPError(url, 503, 'Service Unavailable', hdrs=None, fp=None)
                return FakeResponse(contenu, status=200)

            cfg = dr4.ConfigDR4(
                miroirs_cdn=['https://miroir1.test/gdr4/', 'https://miroir2.test/gdr4/', 'https://miroir3.test/gdr4/'],
                pause_fichier=os.path.join(td, 'no_pause.txt'),
                avancement_fichier=os.path.join(td, 'av', 'gaia_dr4.txt'),
                max_essais=3,
                backoff_base_s=1.0,
            )
            sleeps = []
            _, lignes, _, url_ok = dr4.traiter_un_fichier(
                td,
                'data/region=000/sector_001/GaiaSource_000_001_001.parquet',
                md5,
                cfg,
                opener=opener_bascule,
                disk_usage_fn=lambda _: FakeUsage(2000 * go, 1000 * go, 500 * go),
                sleep_fn=sleeps.append,
            )
            self.assertEqual(lignes, 2)
            self.assertIn('miroir3.test', url_ok)
            self.assertEqual(len(visites), 3)
            self.assertEqual(sleeps, [])
            self.assertTrue(os.path.exists(os.path.join(td, 'GaiaSource_000_001_001.parquet')))

            tours = {'n': 0}
            sleeps_b = []

            def opener_backoff(req, timeout):
                tours['n'] += 1
                if tours['n'] <= 4:
                    raise urllib.error.HTTPError(req.full_url, 503, 'Service Unavailable', hdrs=None, fp=None)
                return FakeResponse(contenu, status=200)

            dst_b = os.path.join(td, 'backoff.parquet')
            _, h_b = dr4.telecharger_multi_miroirs(
                'data/region=000/sector_001/GaiaSource_000_001_001.parquet',
                dst_b,
                ['https://m1.test/gdr4/', 'https://m2.test/gdr4/'],
                max_essais=4,
                backoff_base_s=1.0,
                backoff_max_s=10.0,
                algo_hash='md5',
                opener=opener_backoff,
                sleep_fn=sleeps_b.append,
            )
            self.assertEqual(h_b, md5)
            self.assertEqual(sleeps_b, [1.0, 2.0])

    def test_rejet_somme_corrompue_et_parser_sommes(self):
        go = dr4.OCTETS_PAR_GO
        liste = (
            '# commentaire\n'
            '41168b74b704f5ad05cd3a170dab787c  ./data/region=000/sector_001/GaiaSource_000_001_001.parquet\n'
            'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855 *GaiaSource_000002.csv.gz\n'
        )
        entrees = dr4.parser_liste_sommes(liste)
        self.assertEqual(len(entrees), 2)
        self.assertEqual(entrees[0][0], 'data/region=000/sector_001/GaiaSource_000_001_001.parquet')
        self.assertEqual(dr4.algo_empreinte(entrees[0][1]), 'md5')
        self.assertEqual(dr4.algo_empreinte(entrees[1][1]), 'sha256')

        with tempfile.TemporaryDirectory() as td:
            src_gz = os.path.join(td, 'ok.csv.gz')
            contenu = fabriquer_ecsv_gz(src_gz)
            cfg = dr4.ConfigDR4(
                miroirs_cdn=['https://m1.test/gdr4/'],
                pause_fichier=os.path.join(td, 'no_pause.txt'),
            )
            with self.assertRaises(RuntimeError):
                dr4.traiter_un_fichier(
                    td,
                    'GaiaSource_bad.csv.gz',
                    '0' * 64,
                    cfg,
                    opener=lambda req, timeout: FakeResponse(contenu, 200),
                    disk_usage_fn=lambda _: FakeUsage(2000 * go, 1000 * go, 500 * go),
                )
            self.assertFalse(os.path.exists(os.path.join(td, 'GaiaSource_bad.parquet')))
            self.assertFalse(os.path.exists(os.path.join(td, 'en_cours_GaiaSource_bad.csv.gz')))

    def test_trous_noirs_regle_de_verite_et_voparquet(self):
        with tempfile.TemporaryDirectory() as td:
            jpath = os.path.join(td, 'gaia_dr4_bh.json')
            tpath = os.path.join(td, 'gaia_dr4_bh.tsv')
            cfg = dr4.ConfigDR4(
                miroirs_bh_cdn=['https://cdn.test/BhTwoBodyOrbit/'],
                miroirs_tap=[('ESA TAP', 'https://esa.test/tap')],
            )

            # 1. Tous les miroirs en 503 -> aucun fichier créé (règle de vérité)
            rep_err = dr4.recuperer_trous_noirs_dr4(
                cfg,
                sortie_json=jpath,
                sortie_tsv=tpath,
                opener=lambda req, timeout: (_ for _ in ()).throw(
                    urllib.error.HTTPError(req.full_url, 503, 'Service Unavailable', hdrs=None, fp=None)
                ),
            )
            self.assertFalse(rep_err['ecrit'])
            self.assertEqual(rep_err['nb_objets'], 0)
            self.assertFalse(os.path.exists(jpath))
            self.assertFalse(os.path.exists(tpath))

            # 2. VOParquet BhTwoBodyOrbit avec MD5 vérifié -> filtre confidence_level == 1, écrit JSON + TSV 11 cols
            bh_bytes = fabriquer_bh_voparquet_bytes()
            bh_md5 = hashlib.md5(bh_bytes).hexdigest()

            def opener_cdn_bh(req, timeout):
                if req.full_url.endswith('_MD5SUM.txt'):
                    return FakeResponse(f'{bh_md5}  ./data/BhTwoBodyOrbit.parquet\n'.encode('utf-8'), 200)
                return FakeResponse(bh_bytes, 200)

            rep_ok = dr4.recuperer_trous_noirs_dr4(cfg, sortie_json=jpath, sortie_tsv=tpath, opener=opener_cdn_bh)
            self.assertTrue(rep_ok['ecrit'])
            self.assertEqual(rep_ok['nb_objets'], 1)  # seule la ligne confidence_level == 1 est gardée
            self.assertTrue(os.path.exists(jpath))
            self.assertTrue(os.path.exists(tpath))
            lignes = [l for l in lire_texte(tpath).splitlines() if l and not l.startswith('#')]
            self.assertEqual(len(lignes), 2)
            self.assertEqual(len(lignes[0].split('\t')), 11)
            self.assertEqual(len(lignes[1].split('\t')), 11)
            self.assertTrue(lignes[1].startswith('Gaia BH21\t32.148160\t-37.375850\t199.26\t'))


if __name__ == '__main__':
    unittest.main(verbosity=2)
