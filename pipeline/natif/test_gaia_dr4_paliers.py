"""Tests unitaires pour les paliers Gaia DR4 (extraction, enrichissement RV, streaming HEALPix)."""
from __future__ import annotations

import json
import os
import struct
import sys
import tempfile
import unittest

import numpy as np
import pyarrow as pa
import pyarrow.parquet as pq

_ICI = os.path.dirname(os.path.abspath(__file__))
if _ICI not in sys.path:
    sys.path.insert(0, _ICI)

import gaia_dr4_archiver_drive as arch_mod  # noqa: E402
import gaia_dr4_enrichir_rv as rv_mod  # noqa: E402
import gaia_dr4_flux_complet as flux_mod  # noqa: E402

PC_DIR = os.path.normpath(os.path.join(_ICI, '..', '..', 'donnees', 'pc'))


class TestGaiaDr4Paliers(unittest.TestCase):
    def test_paliers_manifeste_et_tsv_reels(self) -> None:
        man_path = os.path.join(PC_DIR, 'gaia_dr4_manifeste.json')
        self.assertTrue(os.path.exists(man_path))
        with open(man_path, 'r', encoding='utf-8') as f:
            man = json.load(f)
        p1 = man['palier1']
        self.assertEqual(p1['exoplanetes_confirmees'], 925)
        self.assertEqual(p1['exoplanetes_candidates'], 8667)
        self.assertEqual(p1['exoplanetes_spurious_ecartees'], 3)
        self.assertEqual(p1['m31_membres_p50'], 46026)
        self.assertEqual(p1['m33_membres_p50'], 27577)

        # Aucune entrée SPURIOUS dans gaia_dr4_exoplanetes.tsv
        with open(os.path.join(PC_DIR, 'gaia_dr4_exoplanetes.tsv'), 'r', encoding='utf-8') as f:
            txt = f.read()
        self.assertNotIn('\tSPURIOUS\t', txt)

        # JSON valide sans NaN dans lmc_smc_resume.json
        with open(os.path.join(PC_DIR, 'gaia_dr4_lmc_smc_resume.json'), 'r', encoding='utf-8') as f:
            lmc = json.load(f, parse_constant=lambda c: (_ for _ in ()).throw(ValueError(f'Constante JSON invalide: {c}')))
        self.assertEqual(lmc['membres_lmc_p50'], 12735921)
        self.assertEqual(lmc['membres_smc_p50'], 2224767)

    def test_enrichir_rv_synthetique_preserve_octree_et_hardlink(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            n = 3
            sids = np.array([101, 202, 303], dtype='<i8')
            ids_path = os.path.join(tmp, 'gaia_ids.bin')
            with open(ids_path, 'wb') as f:
                f.write(b'UNIVIDS1' + struct.pack('<Q', n))
                f.write(sids.tobytes())

            leaves = np.zeros(1, dtype=np.dtype([('min', '<f4', 3), ('n', '<u4'), ('max', '<f4', 3), ('r0', '<u4'), ('premier', '<u8'), ('r1', '<u8')]))
            leaves['min'][0] = [-10.0, -10.0, -10.0]
            leaves['max'][0] = [10.0, 10.0, 10.0]
            leaves['n'][0] = n
            leaves['premier'][0] = 0

            rec = np.zeros(n, dtype=rv_mod.DTYPE_ETOILE)
            rec['x'] = [1.0, 5.0, 40.0]
            rec['f'] = [0, 4, 0]  # étoile 1 a déjà le drapeau rééquilibrage (bit 2 = 4)

            vel = np.zeros((n, 4), dtype='<i2')
            vel[:, 3] = [0, 125, 0]

            head = bytearray(4096)
            head[:20] = b'UNIVGAI1' + struct.pack('<QI', n, 1)
            src_bin = os.path.join(tmp, 'gaia.bin')
            with open(src_bin, 'wb') as f:
                f.write(head)
                for arr in (leaves, rec, vel):
                    b = arr.tobytes()
                    f.write(b + b'\0' * (-len(b) % 64))

            rv_dir = os.path.join(tmp, 'rv')
            os.makedirs(rv_dir, exist_ok=True)
            tb = pa.table({
                'source_id': pa.array([202, 999], type=pa.int64()),
                'ra': pa.array([45.0, 10.0], type=pa.float64()),
                'dec': pa.array([0.0, 0.0], type=pa.float64()),
                'parallax': pa.array([200.0, 50.0], type=pa.float64()),
                'parallax_error': pa.array([0.1, 0.1], type=pa.float64()),
                'pmra': pa.array([10.0, 5.0], type=pa.float64()),
                'pmra_error': pa.array([0.05, 0.05], type=pa.float64()),
                'pmdec': pa.array([0.0, 0.0], type=pa.float64()),
                'pmdec_error': pa.array([0.05, 0.05], type=pa.float64()),
                'radial_velocity': pa.array([-30.0, 15.0], type=pa.float64()),
                'radial_velocity_error': pa.array([0.5, 0.5], type=pa.float64()),
            })
            pq.write_table(tb, os.path.join(rv_dir, 'part0.parquet'))

            dst_bin = os.path.join(tmp, 'gaia_dr4.bin')
            link_pc = os.path.join(tmp, 'pc_gaia.bin')
            bak_dr3 = os.path.join(tmp, 'gaia.bin.dr3.bak')

            res = rv_mod.enrichir_binaire(
                src_bin,
                ids_path,
                rv_dir,
                dst_bin,
                hardlink_targets=[src_bin, link_pc],
                backup_dr3=bak_dr3,
            )
            self.assertEqual(res['etoiles_enrichies_dr4'], 1)
            self.assertEqual(res['rv_avant'], 0)
            self.assertEqual(res['rv_apres'], 1)
            self.assertEqual(res['voisinage_10pc_etoiles'], 2)
            self.assertEqual(res['voisinage_10pc_rv_apres'], 1)
            self.assertTrue(os.path.exists(bak_dr3))
            self.assertGreaterEqual(os.stat(link_pc).st_nlink, 2)

            # Le bit rééquilibrage (4) + bits RV (1) et fiable (2) doivent être présents sur l'étoile 1 (= 7)
            off_stars = 4096 + rv_mod._aligner64(len(leaves) * 48)
            off_vel = off_stars + rv_mod._aligner64(n * 16)
            rec_out = np.memmap(dst_bin, dtype=rv_mod.DTYPE_ETOILE, mode='r', offset=off_stars, shape=(n,))
            vel_out = np.memmap(dst_bin, dtype='<i2', mode='r', offset=off_vel, shape=(n, 4))
            self.assertEqual(int(rec_out['f'][1]), 7)
            self.assertEqual(int(vel_out[1, 3]), 125)
            self.assertNotEqual(int(vel_out[1, 0]), 0)
            del rec_out, vel_out

    def test_flux_complet_healpix_et_extraction_shard(self) -> None:
        # Gaia nested HEALPix ordre 7 : 0..196607
        hp0 = flux_mod.healpix_nested_ordre7(np.array([0, (196607 << 45) | 12345], dtype=np.int64))
        self.assertEqual(hp0.tolist(), [0, 196607])

        with tempfile.TemporaryDirectory() as tmp:
            pq_path = os.path.join(tmp, 'GaiaSource_000.parquet')
            tb = pa.table({
                'source_id': pa.array([1 << 45, 2 << 45, 3 << 45], type=pa.int64()),
                'ra': pa.array([10.0, 20.0, 30.0], type=pa.float64()),
                'dec': pa.array([0.0, 1.0, -1.0], type=pa.float64()),
                'parallax': pa.array([25.0, 7.0, -1.0], type=pa.float32()),
                'parallax_error': pa.array([1.0, 1.0, 2.0], type=pa.float32()),  # ratios: 25 (>10 A), 7 (5..10 B), négatif (C)
                'pmra': pa.array([1.0, 2.0, 3.0], type=pa.float32()),
                'pmdec': pa.array([1.0, 2.0, 3.0], type=pa.float32()),
                'phot_g_mean_mag': pa.array([10.0, 12.0, 15.0], type=pa.float32()),
                'bp_rp': pa.array([0.8, 1.1, np.nan], type=pa.float32()),
                'ruwe': pa.array([1.0, 1.0, 1.2], type=pa.float32()),
            })
            pq.write_table(tb, pq_path)

            flux_a = os.path.join(tmp, 'flux_a')
            flux_b = os.path.join(tmp, 'flux_b')
            res = flux_mod.traiter_shard_parquet(pq_path, flux_a, flux_b, 'GaiaSource_000')
            self.assertEqual(res['n_total'], 3)
            self.assertEqual(res['n_a'], 1)
            self.assertEqual(res['n_b'], 1)
            self.assertEqual(int(res['c_count'].sum()), 3)
            self.assertEqual(int(res['c_count_bprp'].sum()), 2)
            self.assertTrue(os.path.exists(os.path.join(flux_a, 'GaiaSource_000.npz')))
            self.assertTrue(os.path.exists(os.path.join(flux_b, 'GaiaSource_000.npz')))

    def test_resolution_drive_et_archivage_tar(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            pc_sim = os.path.join(tmp, 'pc')
            drive_root = os.path.join(tmp, 'drive_univers')
            tuiles = os.path.join(drive_root, 'tuiles')
            os.makedirs(pc_sim)
            os.makedirs(tuiles)
            with open(os.path.join(pc_sim, 'tuiles_dossier.txt'), 'w', encoding='utf-8') as f:
                f.write(tuiles + '\n')

            res_drive = flux_mod.resoudre_dossier_drive_dr4(pc_sim)
            self.assertEqual(res_drive, os.path.join(drive_root, 'archives', 'gaia_dr4'))

            # Tester l'empaquetage en .tar + SHA256 + suppression des sources locales
            src_dir = os.path.join(tmp, 'src_palier')
            os.makedirs(os.path.join(src_dir, 'sub'))
            for i in range(3):
                with open(os.path.join(src_dir, 'sub', f'f{i}.parquet'), 'wb') as f:
                    f.write(b'PAR1' + bytes([i]) * 1024)

            paquets_dir = os.path.join(res_drive, 'paquets')
            tampon = os.path.join(tmp, 'tampon_arch')
            out = arch_mod.archiver_dossier_en_paquets(
                src_dir,
                'test_lot',
                paquets_dir,
                tampon,
                taille_paquet_octets=1500,
                verifier_drivefs=False,
            )
            self.assertEqual(out['fichiers_supprimes'], 3)
            self.assertGreaterEqual(out['paquets'], 2)
            self.assertFalse(os.path.exists(os.path.join(src_dir, 'sub', 'f0.parquet')))
            self.assertTrue(os.path.exists(os.path.join(paquets_dir, 'SHA256SUMS.txt')))
            sha_map = arch_mod._lire_manifeste_sha256(os.path.join(paquets_dir, 'SHA256SUMS.txt'))
            self.assertEqual(len(sha_map), out['paquets'])


if __name__ == '__main__':
    unittest.main()
