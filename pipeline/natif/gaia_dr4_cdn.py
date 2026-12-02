#!/usr/bin/env python3
"""Chaîne de migration Gaia DR4 (sortie ESA 2 décembre 2026) -> Parquet zstd + sonde + trous noirs dormants.

Inspiré de pipeline/natif/gaia_cdn.py (Gaia DR3), modernisé pour l'architecture réelle de Gaia DR4 (`gdr4`) :
- Multi-miroirs configurables (ESA CDN `https://cdn.gea.esac.esa.int/Gaia/gdr4/GaiaSource/`, ESA TAP, VizieR CDS,
  GAVO ARI) avec backoff exponentiel et bascule automatique sur timeout / HTTP 429 / 502 / 503 / 504.
- Support natif du format réel Gaia DR4 **VOParquet** (`.parquet`, 2 813 fichiers dans `Gaia/gdr4/GaiaSource/`,
  586 Go SI ; et 84 325 724 sources RV dans `Gaia/gdr4/GaiaSourceWithRv/`, 29 Go SI) ainsi que du format
  ECSV `.csv.gz` (miroirs/repli), avec reprise fichier par fichier et écriture atomique `.part` -> `.parquet`.
- Vérification d'intégrité publiée (SHA256 prioritaire, repli MD5 via `_MD5SUM.txt`) avant conversion Parquet zstd.
- Colonnes DR4 conservées sans altérer la mesure brute :
  `source_id`, `ra`, `dec` (float64, ICRS), `parallax`, `parallax_error`, `tentative_parallax_bias`,
  `pmra`, `pmra_error`, `pmdec`, `pmdec_error`, `radial_velocity`, `radial_velocity_error`,
  `phot_g_mean_mag`, `bp_rp`, `ruwe`, `astrometry_origin`, `non_single_star`, `ag`, `ebpminrp`,
  `ag_gspphot`, `ebpminrp_gspphot`, `distance_gspphot`.
- Correction de point zéro parallaxe configurable (`--zp-mas`, défaut `-0.017` mas = `-17 µas`, valeur provisoire
  Lindegren et al. 2021 DR3 utilisée lorsque `tentative_parallax_bias` est absent/nul ou en mode fixe) stockée dans
  la colonne séparée `parallax_corr = parallax - zp` sans jamais écraser la parallaxe mesurée brute `parallax`.
- Garde-fou espace disque strict : refuse / met en pause dès que l'espace libre du volume cible passe sous 150 Go
  (configurable via `--min-libre-go`).
- Respect de la pause jeu/GPU (`C:/tmp/natif/pause_carte.txt`) et écriture atomique (`.tmp` -> `.txt`) de l'avancement
  dans `donnees/pc/avancement/gaia_dr4.txt` (format de `pipeline/natif/avancement.py`).
- Mode `--sonde` : vérifie l'état réel des miroirs ESA CDN / ESA TAP / VizieR / GAVO sans rien simuler.
- Mode `--trous-noirs` : télécharge le catalogue officiel ESA DR4
  `Gaia/gdr4/Performance_verification/BhTwoBodyOrbit/data/BhTwoBodyOrbit.parquet` (contrôlé par `_MD5SUM.txt`),
  avec repli TAP, et écrit `donnees/raw/gaia_dr4_bh.json` et `donnees/pc/gaia_dr4_bh.tsv` (compatible
  `natif/src/trous_noirs_catalogue.h`) UNIQUEMENT pour les trous noirs confirmés réellement retournés.

Usages :
  python pipeline/natif/gaia_dr4_cdn.py --sonde [--timeout 15]
  python pipeline/natif/gaia_dr4_cdn.py --trous-noirs [--timeout 20]
  python pipeline/natif/gaia_dr4_cdn.py <dossier_sortie> [--simultanes 4] [--zp-mas -0.017] [--min-libre-go 150]
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import datetime as dt
import gzip
import hashlib
import io
import json
import math
import os
import re
import shutil
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
from dataclasses import dataclass, field
from typing import Callable, Sequence

if hasattr(sys.stdout, 'reconfigure'):
    sys.stdout.reconfigure(encoding='utf-8')

ICI = os.path.dirname(os.path.abspath(__file__))
RACINE = os.path.normpath(os.path.join(ICI, '..', '..'))
PC_DIR = os.environ.get('UNIVERS_PC_DIR', '').strip() or os.path.join(RACINE, 'donnees', 'pc')
RAW_DIR = os.path.join(RACINE, 'donnees', 'raw')
AVANCEMENT_DIR = os.path.join(PC_DIR, 'avancement')
AVANCEMENT_FICHIER = os.path.join(AVANCEMENT_DIR, 'gaia_dr4.txt')
PAUSE_FICHIER = os.environ.get('UNIVERS_PAUSE_FICHIER', '').strip() or r'C:\tmp\natif\pause_carte.txt'

USER_AGENT = 'univers-pipeline-gaia-dr4/1.1'

# Garde-fou espace disque strict : 150 Go (en Gio = 150 * 1024^3 octets, plus conservateur que 150e9)
SEUIL_ESPACE_DISQUE_GO = 150.0
OCTETS_PAR_GO = 1024 ** 3

# Point zéro parallaxe par défaut : -17 µas = -0.017 mas (Lindegren et al. 2021, A&A 649, A4, défaut documenté
# lorsque `tentative_parallax_bias` DR4 n'est pas utilisé ou absent).
ZP_PARALLAXE_DEFAUT_MAS = -0.017
ZP_SOURCE_DEFAUT = 'provisoire DR3 Lindegren et al. 2021 (-17 uas) en attente fonction ZP Gaia DR4 finale'

# Miroirs CDN configurables (ordre de priorité : ESA CDN77 officiel DR4 VOParquet -> VizieR -> GAVO)
MIROIRS_CDN_DEFAUT: tuple[str, ...] = (
    'https://cdn.gea.esac.esa.int/Gaia/gdr4/GaiaSource/',
    'https://cdsarc.cds.unistra.fr/ftp/I/360/',
    'https://gaia.ari.uni-heidelberg.de/data/gdr4/GaiaSource/',
)

MIROIRS_BH_CDN_DEFAUT: tuple[str, ...] = (
    'https://cdn.gea.esac.esa.int/Gaia/gdr4/Performance_verification/BhTwoBodyOrbit/',
)

MIROIRS_TAP_DEFAUT: tuple[tuple[str, str], ...] = (
    ('ESA TAP', 'https://gea.esac.esa.int/tap-server/tap'),
    ('VizieR TAP', 'https://tapvizier.cds.unistra.fr/TAPVizieR/tap'),
    ('GAVO TAP', 'https://gaia.ari.uni-heidelberg.de/tap'),
)

# Colonnes conservées pour Gaia DR4 (supporte à la fois les noms réels VOParquet DR4 et les alias DR3/ECSV)
COLS_DR4: tuple[str, ...] = (
    'source_id',
    'ra',
    'dec',
    'parallax',
    'parallax_error',
    'tentative_parallax_bias',
    'pmra',
    'pmra_error',
    'pmdec',
    'pmdec_error',
    'radial_velocity',
    'radial_velocity_error',
    'phot_g_mean_mag',
    'bp_rp',
    'ruwe',
    'astrometry_origin',
    'non_single_star',
    'ag',
    'ebpminrp',
    'ag_gspphot',
    'ebpminrp_gspphot',
    'distance_gspphot',
)

CODES_HTTP_REESSAI = {408, 425, 429, 500, 502, 503, 504}


class EspaceDisqueInsuffisant(RuntimeError):
    """Levée lorsque l'espace libre sur le volume cible passe sous le seuil strict (150 Go)."""


class PauseDemandee(RuntimeError):
    """Levée en mode non-bloquant si le fichier de pause jeu/GPU est présent."""


@dataclass
class ConfigDR4:
    miroirs_cdn: list[str] = field(default_factory=lambda: list(MIROIRS_CDN_DEFAUT))
    miroirs_bh_cdn: list[str] = field(default_factory=lambda: list(MIROIRS_BH_CDN_DEFAUT))
    miroirs_tap: list[tuple[str, str]] = field(default_factory=lambda: list(MIROIRS_TAP_DEFAUT))
    zp_mas: float = ZP_PARALLAXE_DEFAUT_MAS
    zp_source: str = ZP_SOURCE_DEFAUT
    utiliser_zp_dr4_colonne: bool = False
    min_libre_go: float = SEUIL_ESPACE_DISQUE_GO
    pause_fichier: str = PAUSE_FICHIER
    avancement_fichier: str = AVANCEMENT_FICHIER
    timeout_s: float = 30.0
    max_essais: int = 4
    backoff_base_s: float = 2.0
    backoff_max_s: float = 120.0
    pause_poll_s: float = 30.0
    bloquer_sur_pause: bool = True
    bloquer_sur_disque: bool = False


# --------------------------------------------------------------------------- utilitaires système & avancement

def iso_local(ts: float | None = None) -> str:
    return dt.datetime.fromtimestamp(time.time() if ts is None else ts).strftime('%Y-%m-%dT%H:%M:%S')


def ecrire_avancement(
    chemin: str,
    *,
    nom: str = 'Migration Gaia DR4 (ESA CDN -> Parquet zstd)',
    fait: int | float = 0,
    total: int | float = 0,
    unite: str = 'fichiers',
    debut: str = '',
    maj: str | None = None,
    etat: str = 'en cours',
    detail: str = '',
) -> None:
    """Écriture atomique (.tmp -> .txt) compatible avec `pipeline/natif/avancement.py`."""
    dossier = os.path.dirname(os.path.abspath(chemin))
    os.makedirs(dossier, exist_ok=True)
    if maj is None:
        maj = iso_local()
    if not debut:
        debut = maj
    lignes = (
        ('nom', nom),
        ('fait', fait),
        ('total', total),
        ('unite', unite),
        ('debut', debut),
        ('maj', maj),
        ('etat', etat),
        ('detail', detail.replace('\n', ' ').strip()),
    )
    contenu = ''.join(f'{k}={v}\n' for k, v in lignes)
    base = chemin[:-4] if chemin.endswith('.txt') else chemin
    tmp = base + '.tmp'
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        f.write(contenu)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, chemin)


def espace_libre_go(chemin: str, disk_usage_fn: Callable = shutil.disk_usage) -> float:
    """Retourne l'espace libre en Gio sur le volume contenant `chemin`."""
    cible = os.path.abspath(chemin)
    while not os.path.exists(cible):
        parent = os.path.dirname(cible)
        if parent == cible:
            break
        cible = parent
    return disk_usage_fn(cible).free / OCTETS_PAR_GO


def verifier_espace_disque(
    chemin: str,
    min_libre_go: float = SEUIL_ESPACE_DISQUE_GO,
    disk_usage_fn: Callable = shutil.disk_usage,
) -> float:
    """Vérifie que le volume cible dispose d'au moins `min_libre_go` Gio libres ; sinon lève EspaceDisqueInsuffisant."""
    libre = espace_libre_go(chemin, disk_usage_fn=disk_usage_fn)
    if libre < min_libre_go:
        raise EspaceDisqueInsuffisant(
            f'Espace libre insuffisant sur {os.path.abspath(chemin)} : '
            f'{libre:.2f} Go libres < seuil strict {min_libre_go:.1f} Go'
        )
    return libre


def est_en_pause(pause_fichier: str = PAUSE_FICHIER) -> bool:
    return bool(pause_fichier) and os.path.exists(pause_fichier)


def attendre_fin_pause(
    cfg: ConfigDR4,
    *,
    fait: int = 0,
    total: int = 0,
    debut: str = '',
    sleep_fn: Callable[[float], None] = time.sleep,
) -> bool:
    """Si `pause_fichier` existe, journalise `etat=en pause` et attend sa disparition (ou lève PauseDemandee)."""
    if not est_en_pause(cfg.pause_fichier):
        return False
    ecrire_avancement(
        cfg.avancement_fichier,
        fait=fait,
        total=total,
        debut=debut,
        etat='en pause',
        detail=f'Pause demandée ({cfg.pause_fichier} présent — jeu/GPU prioritaire)',
    )
    if not cfg.bloquer_sur_pause:
        raise PauseDemandee(f'Pause active : {cfg.pause_fichier}')
    while est_en_pause(cfg.pause_fichier):
        sleep_fn(cfg.pause_poll_s)
    ecrire_avancement(
        cfg.avancement_fichier,
        fait=fait,
        total=total,
        debut=debut,
        etat='en cours',
        detail='Reprise après levée de la pause jeu/GPU',
    )
    return True


# --------------------------------------------------------------------------- parallaxe ZP & intégrité

def appliquer_zp_parallaxe(parallax_mas: float | None, zp_mas: float = ZP_PARALLAXE_DEFAUT_MAS) -> float | None:
    """Applique la correction de point zéro : pi_corr = pi_brut - zp_mas.

    Convention Gaia (Lindegren et al. 2021 ; Gaia DR4 `tentative_parallax_bias`) : le biais est négatif
    (~ -17 µas en DR3, ~ -50 µas pour les étoiles brillantes en DR4), donc soustraire zp_mas augmente la parallaxe.
    """
    if parallax_mas is None or (isinstance(parallax_mas, float) and not math.isfinite(parallax_mas)):
        return None
    return float(parallax_mas) - float(zp_mas)


def algo_empreinte(empreinte_attendue: str) -> str:
    h = empreinte_attendue.strip().lower()
    if len(h) == 64:
        return 'sha256'
    if len(h) == 32:
        return 'md5'
    raise ValueError(f"Longueur d'empreinte non reconnue ({len(h)} caractères) : {empreinte_attendue!r}")


def calculer_empreinte(chemin: str, algo: str) -> str:
    h = hashlib.new(algo)
    with open(chemin, 'rb') as f:
        while bloc := f.read(1 << 20):
            h.update(bloc)
    return h.hexdigest()


def verifier_empreinte(chemin: str, empreinte_attendue: str) -> tuple[bool, str, str]:
    algo = algo_empreinte(empreinte_attendue)
    obtenue = calculer_empreinte(chemin, algo)
    return obtenue.lower() == empreinte_attendue.strip().lower(), algo, obtenue


def _est_fichier_donnees(nom: str) -> bool:
    return nom.endswith('.parquet') or nom.endswith('.csv.gz')


def _nettoyer_chemin_relatif(nom: str) -> str:
    s = nom.strip().lstrip('*')
    while s.startswith('./'):
        s = s[2:]
    return s.lstrip('/')


def parser_liste_sommes(texte: str) -> list[tuple[str, str]]:
    """Parse `_SHA256SUM.txt` ou `_MD5SUM.txt` (accepte `.parquet` VOParquet DR4 et `.csv.gz` ECSV)."""
    entrees: list[tuple[str, str]] = []
    for ligne in texte.splitlines():
        l = ligne.strip()
        if not l or l.startswith('#'):
            continue
        parts = l.split()
        if len(parts) < 2:
            continue
        a, b = parts[0].strip(), _nettoyer_chemin_relatif(parts[1])
        a_clean = _nettoyer_chemin_relatif(a)
        if _est_fichier_donnees(b) and len(a) in (32, 64):
            entrees.append((b, a.lower()))
        elif _est_fichier_donnees(a_clean) and len(parts[1]) in (32, 64):
            entrees.append((a_clean, parts[1].strip().lower()))
    return entrees


def nom_parquet_sortie(nom_source: str) -> str:
    base = os.path.basename(_nettoyer_chemin_relatif(nom_source))
    if base.endswith('.csv.gz'):
        return base[:-7] + '.parquet'
    if base.endswith('.parquet'):
        return base
    return base + '.parquet'


# --------------------------------------------------------------------------- réseau multi-miroirs avec backoff

def delai_backoff(essai: int, base_s: float = 2.0, max_s: float = 120.0) -> float:
    return min(max_s, base_s * (2 ** max(0, essai)))


def _ouvrir_url_defaut(req: urllib.request.Request, timeout: float):
    return urllib.request.urlopen(req, timeout=timeout)


def telecharger_multi_miroirs(
    nom_relatif: str,
    destination: str,
    miroirs: Sequence[str],
    *,
    timeout_s: float = 60.0,
    max_essais: int = 4,
    backoff_base_s: float = 2.0,
    backoff_max_s: float = 120.0,
    algo_hash: str | None = None,
    opener: Callable = _ouvrir_url_defaut,
    sleep_fn: Callable[[float], None] = time.sleep,
) -> tuple[str, str | None]:
    """Télécharge `nom_relatif` en essayant les miroirs dans l'ordre avec backoff exponentiel."""
    if not miroirs:
        raise RuntimeError('Aucun miroir configuré')

    rel = _nettoyer_chemin_relatif(nom_relatif)
    erreurs: list[str] = []
    for essai in range(max_essais):
        reessayer_plus_tard = False
        for base in miroirs:
            url = base.rstrip('/') + '/' + rel
            req = urllib.request.Request(url, headers={'User-Agent': USER_AGENT})
            h = hashlib.new(algo_hash) if algo_hash else None
            tmp = destination + '.dl'
            try:
                with opener(req, timeout_s) as resp, open(tmp, 'wb') as out:
                    status = getattr(resp, 'status', 200)
                    if status is not None and status >= 400:
                        raise urllib.error.HTTPError(url, status, f'HTTP {status}', hdrs=None, fp=None)
                    while True:
                        bloc = resp.read(1 << 20)
                        if not bloc:
                            break
                        out.write(bloc)
                        if h is not None:
                            h.update(bloc)
                os.replace(tmp, destination)
                return url, (h.hexdigest() if h is not None else None)
            except urllib.error.HTTPError as e:
                if os.path.exists(tmp):
                    os.remove(tmp)
                erreurs.append(f'{url} -> HTTP {e.code}')
                if e.code in CODES_HTTP_REESSAI:
                    reessayer_plus_tard = True
                continue
            except (urllib.error.URLError, TimeoutError, OSError) as e:
                if os.path.exists(tmp):
                    os.remove(tmp)
                erreurs.append(f'{url} -> {type(e).__name__}: {e}')
                reessayer_plus_tard = True
                continue
        if not reessayer_plus_tard or essai + 1 >= max_essais:
            break
        sleep_fn(delai_backoff(essai, backoff_base_s, backoff_max_s))

    raise RuntimeError(f'Échec téléchargement {rel} sur tous les miroirs : ' + ' ; '.join(erreurs[-6:]))


# --------------------------------------------------------------------------- conversion VOParquet / CSV.GZ -> Parquet zstd

def compter_lignes_commentaire_gz(chemin_gz: str) -> int:
    """Compte exactement les lignes d'en-tête ECSV commençant par `#` dans un `.csv.gz`."""
    n = 0
    with gzip.open(chemin_gz, 'rt', encoding='utf-8', errors='replace') as f:
        for ligne in f:
            if ligne.startswith('#'):
                n += 1
            else:
                break
    return n


def _normaliser_et_ecrire_table(
    tb,
    chemin_parquet: str,
    *,
    zp_mas: float = ZP_PARALLAXE_DEFAUT_MAS,
    zp_source: str = ZP_SOURCE_DEFAUT,
    utiliser_zp_dr4_colonne: bool = False,
) -> int:
    import pyarrow as pa
    import pyarrow.compute as pac
    import pyarrow.parquet as pq

    champs = []
    for c in tb.column_names:
        if c == 'source_id':
            champs.append((c, pa.int64()))
        elif c in ('ra', 'dec'):
            champs.append((c, pa.float64()))
        elif c == 'non_single_star':
            champs.append((c, pa.int16()))
        elif c == 'astrometry_origin':
            champs.append((c, pa.string()))
        else:
            champs.append((c, pa.float32()))
    tb = tb.cast(pa.schema(champs))

    if 'parallax' in tb.column_names:
        pi_brute = tb['parallax'].cast(pa.float64())
        if utiliser_zp_dr4_colonne and 'tentative_parallax_bias' in tb.column_names:
            zp_col = pac.coalesce(
                tb['tentative_parallax_bias'].cast(pa.float64()),
                pa.scalar(float(zp_mas), type=pa.float64()),
            )
            pi_corr = pac.subtract(pi_brute, zp_col).cast(pa.float32())
            zp_mode = 'tentative_parallax_bias (repli zp_mas)'
        else:
            pi_corr = pac.subtract(pi_brute, pa.scalar(float(zp_mas), type=pa.float64())).cast(pa.float32())
            zp_mode = 'constante configurable'
        tb = tb.append_column('parallax_corr', pi_corr)
    else:
        zp_mode = 'absent'

    meta = dict(tb.schema.metadata or {})
    meta.update({
        b'gaia_release': b'DR4',
        b'gaia_dr4_zp_mas': f'{zp_mas:.6f}'.encode('utf-8'),
        b'gaia_dr4_zp_mode': zp_mode.encode('utf-8'),
        b'gaia_dr4_zp_source': zp_source.encode('utf-8'),
        b'gaia_dr4_parallax_raw_preserved': b'true',
    })
    tb = tb.replace_schema_metadata(meta)

    part = chemin_parquet + '.part'
    pq.write_table(tb, part, compression='zstd')
    os.replace(part, chemin_parquet)
    return tb.num_rows


def convertir_csv_gz_en_parquet(
    chemin_gz: str,
    chemin_parquet: str,
    *,
    zp_mas: float = ZP_PARALLAXE_DEFAUT_MAS,
    zp_source: str = ZP_SOURCE_DEFAUT,
    utiliser_zp_dr4_colonne: bool = False,
    colonnes: Sequence[str] = COLS_DR4,
) -> int:
    """Convertit un fichier ECSV compressé (`.csv.gz`) en Parquet zstd avec `parallax_corr`."""
    import pyarrow.csv as pcsv

    skip = compter_lignes_commentaire_gz(chemin_gz)
    with gzip.open(chemin_gz, 'rt', encoding='utf-8', errors='replace') as f:
        for _ in range(skip):
            next(f, None)
        ligne_noms = next(f, '').strip()
    dispo = {c.strip() for c in ligne_noms.split(',') if c.strip()}
    inclure = [c for c in colonnes if c in dispo]
    if not inclure:
        raise RuntimeError(f'Aucune colonne DR4 attendue trouvée dans {chemin_gz}')

    tb = pcsv.read_csv(
        chemin_gz,
        read_options=pcsv.ReadOptions(skip_rows=skip, block_size=1 << 26),
        convert_options=pcsv.ConvertOptions(
            include_columns=inclure,
            null_values=['null', 'NULL', 'NaN', 'nan', ''],
        ),
    )
    return _normaliser_et_ecrire_table(
        tb,
        chemin_parquet,
        zp_mas=zp_mas,
        zp_source=zp_source,
        utiliser_zp_dr4_colonne=utiliser_zp_dr4_colonne,
    )


def convertir_voparquet_en_parquet(
    chemin_source: str,
    chemin_parquet: str,
    *,
    zp_mas: float = ZP_PARALLAXE_DEFAUT_MAS,
    zp_source: str = ZP_SOURCE_DEFAUT,
    utiliser_zp_dr4_colonne: bool = False,
    colonnes: Sequence[str] = COLS_DR4,
) -> int:
    """Réduit un VOParquet officiel Gaia DR4 aux colonnes utiles et l'écrit en Parquet zstd avec `parallax_corr`."""
    import pyarrow.parquet as pq

    schema = pq.read_schema(chemin_source)
    dispo = set(schema.names)
    inclure = [c for c in colonnes if c in dispo]
    if not inclure:
        raise RuntimeError(f'Aucune colonne DR4 attendue trouvée dans {chemin_source}')
    tb = pq.read_table(chemin_source, columns=inclure)
    return _normaliser_et_ecrire_table(
        tb,
        chemin_parquet,
        zp_mas=zp_mas,
        zp_source=zp_source,
        utiliser_zp_dr4_colonne=utiliser_zp_dr4_colonne,
    )


def convertir_source_en_parquet(
    chemin_source: str,
    chemin_parquet: str,
    *,
    zp_mas: float = ZP_PARALLAXE_DEFAUT_MAS,
    zp_source: str = ZP_SOURCE_DEFAUT,
    utiliser_zp_dr4_colonne: bool = False,
    colonnes: Sequence[str] = COLS_DR4,
) -> int:
    if chemin_source.endswith('.parquet'):
        return convertir_voparquet_en_parquet(
            chemin_source,
            chemin_parquet,
            zp_mas=zp_mas,
            zp_source=zp_source,
            utiliser_zp_dr4_colonne=utiliser_zp_dr4_colonne,
            colonnes=colonnes,
        )
    return convertir_csv_gz_en_parquet(
        chemin_source,
        chemin_parquet,
        zp_mas=zp_mas,
        zp_source=zp_source,
        utiliser_zp_dr4_colonne=utiliser_zp_dr4_colonne,
        colonnes=colonnes,
    )


# --------------------------------------------------------------------------- traitement d'un fichier & lot complet

def traiter_un_fichier(
    sortie: str,
    nom: str,
    empreinte_attendue: str,
    cfg: ConfigDR4,
    *,
    deja_envoyes: set[str] | None = None,
    opener: Callable = _ouvrir_url_defaut,
    disk_usage_fn: Callable = shutil.disk_usage,
    sleep_fn: Callable[[float], None] = time.sleep,
) -> tuple[str, int, float, str]:
    """Télécharge, vérifie (SHA256/MD5) et convertit un fichier Gaia DR4 (`.parquet` ou `.csv.gz`) avec reprise."""
    nom_sortie = nom_parquet_sortie(nom)
    final = os.path.join(sortie, nom_sortie)
    if os.path.exists(final) or (deja_envoyes and nom_sortie in deja_envoyes):
        return nom, -1, 0.0, 'cache'

    attendre_fin_pause(cfg, sleep_fn=sleep_fn)
    verifier_espace_disque(sortie, cfg.min_libre_go, disk_usage_fn=disk_usage_fn)

    algo = algo_empreinte(empreinte_attendue)
    brut = os.path.join(sortie, 'en_cours_' + os.path.basename(_nettoyer_chemin_relatif(nom)))
    t0 = time.time()
    try:
        url_ok, hash_obtenu = telecharger_multi_miroirs(
            nom,
            brut,
            cfg.miroirs_cdn,
            timeout_s=cfg.timeout_s,
            max_essais=cfg.max_essais,
            backoff_base_s=cfg.backoff_base_s,
            backoff_max_s=cfg.backoff_max_s,
            algo_hash=algo,
            opener=opener,
            sleep_fn=sleep_fn,
        )
        if hash_obtenu is None:
            ok, _, hash_obtenu = verifier_empreinte(brut, empreinte_attendue)
        else:
            ok = hash_obtenu.lower() == empreinte_attendue.strip().lower()
        if not ok:
            raise RuntimeError(
                f'Somme {algo.upper()} invalide pour {nom} : attendu {empreinte_attendue}, obtenu {hash_obtenu}'
            )
        lignes = convertir_source_en_parquet(
            brut,
            final,
            zp_mas=cfg.zp_mas,
            zp_source=cfg.zp_source,
            utiliser_zp_dr4_colonne=cfg.utiliser_zp_dr4_colonne,
        )
        return nom, lignes, time.time() - t0, url_ok
    finally:
        if os.path.exists(brut):
            try:
                os.remove(brut)
            except OSError:
                pass


def charger_liste_fichiers_cdn(
    cfg: ConfigDR4,
    *,
    opener: Callable = _ouvrir_url_defaut,
    sleep_fn: Callable[[float], None] = time.sleep,
) -> tuple[list[tuple[str, str]], str]:
    """Tente de télécharger `_SHA256SUM.txt` puis `_MD5SUM.txt` sur les miroirs CDN."""
    with tempfile.TemporaryDirectory() as td:
        for nom_somme in ('_SHA256SUM.txt', '_MD5SUM.txt'):
            dst = os.path.join(td, nom_somme)
            try:
                url_ok, _ = telecharger_multi_miroirs(
                    nom_somme,
                    dst,
                    cfg.miroirs_cdn,
                    timeout_s=cfg.timeout_s,
                    max_essais=min(2, cfg.max_essais),
                    backoff_base_s=cfg.backoff_base_s,
                    backoff_max_s=cfg.backoff_max_s,
                    opener=opener,
                    sleep_fn=sleep_fn,
                )
                with open(dst, encoding='utf-8', errors='replace') as f:
                    fichiers = parser_liste_sommes(f.read())
                if fichiers:
                    return fichiers, url_ok
            except RuntimeError:
                continue
    raise RuntimeError('Impossible de récupérer _SHA256SUM.txt ou _MD5SUM.txt Gaia DR4 sur les miroirs configurés')


def executer_migration(
    sortie: str,
    cfg: ConfigDR4,
    *,
    simultanes: int = 4,
    drive: str | None = None,
    limite: int | None = None,
) -> dict:
    """Lance ou reprend le téléchargement complet de Gaia DR4 vers Parquet zstd."""
    os.makedirs(sortie, exist_ok=True)
    debut = iso_local()
    verifier_espace_disque(sortie, cfg.min_libre_go)
    attendre_fin_pause(cfg, fait=0, total=0, debut=debut)

    deja_envoyes: set[str] = set()
    if drive and os.path.isdir(drive):
        deja_envoyes.update(n for n in os.listdir(drive) if n.endswith('.parquet'))

    ecrire_avancement(
        cfg.avancement_fichier,
        fait=0,
        total=0,
        debut=debut,
        etat='en cours',
        detail='Interrogation de la liste officielle SHA256/MD5 Gaia DR4',
    )
    try:
        fichiers, url_liste = charger_liste_fichiers_cdn(cfg)
    except Exception as e:
        ecrire_avancement(
            cfg.avancement_fichier,
            fait=0,
            total=0,
            debut=debut,
            etat='échec',
            detail=f'Gaia DR4 indisponible : {str(e)[:180]}',
        )
        raise

    if limite is not None and limite > 0:
        fichiers = fichiers[:limite]

    total = len(fichiers)
    faits = 0
    lignes_cumul = 0
    t0 = time.time()
    try:
        with cf.ThreadPoolExecutor(max_workers=max(1, simultanes)) as ex:
            futurs = [
                ex.submit(traiter_un_fichier, sortie, nom, empreinte, cfg, deja_envoyes=deja_envoyes)
                for nom, empreinte in fichiers
            ]
            for fu in cf.as_completed(futurs):
                nom, lignes, duree, src = fu.result()
                faits += 1
                if lignes > 0:
                    lignes_cumul += lignes
                libre = espace_libre_go(sortie)
                ecrire_avancement(
                    cfg.avancement_fichier,
                    fait=faits,
                    total=total,
                    debut=debut,
                    etat='en cours',
                    detail=f'{lignes_cumul:,} sources DR4 | {libre:.1f} Go libres | dernier: {os.path.basename(nom)}'.replace(',', ' '),
                )
    except EspaceDisqueInsuffisant as e:
        ecrire_avancement(
            cfg.avancement_fichier,
            fait=faits,
            total=total,
            debut=debut,
            etat='en pause',
            detail=str(e),
        )
        raise
    except Exception as e:
        ecrire_avancement(
            cfg.avancement_fichier,
            fait=faits,
            total=total,
            debut=debut,
            etat='échec',
            detail=str(e)[:200],
        )
        raise

    ecrire_avancement(
        cfg.avancement_fichier,
        fait=faits,
        total=total,
        debut=debut,
        etat='terminé',
        detail=f'{lignes_cumul:,} sources DR4 converties en {time.time() - t0:.0f} s (liste: {url_liste})'.replace(',', ' '),
    )
    return {'faits': faits, 'total': total, 'sources': lignes_cumul, 'liste': url_liste}


# --------------------------------------------------------------------------- sonde réelle & trous noirs DR4

def _requete_http_sonde(url: str, timeout_s: float = 15.0, opener: Callable = _ouvrir_url_defaut, max_octets: int = 512_000) -> dict:
    """Effectue une requête HTTP GET courte et retourne son statut factuel."""
    t0 = time.time()
    req = urllib.request.Request(url, headers={'User-Agent': USER_AGENT})
    try:
        with opener(req, timeout_s) as r:
            code = getattr(r, 'status', 200)
            brut = r.read(max_octets)
            corps = brut.decode('utf-8', errors='replace')
            return {
                'url': url,
                'ok': 200 <= code < 300,
                'http_status': code,
                'latence_s': round(time.time() - t0, 2),
                'octets': len(brut),
                'extrait': corps[:240].replace('\n', ' ').strip(),
                'corps': corps,
                'brut': brut,
                'erreur': None,
            }
    except urllib.error.HTTPError as e:
        corps = ''
        try:
            corps = e.read(4096).decode('utf-8', errors='replace')
        except Exception:
            pass
        return {
            'url': url,
            'ok': False,
            'http_status': e.code,
            'latence_s': round(time.time() - t0, 2),
            'octets': 0,
            'extrait': corps[:200].replace('\n', ' ').strip(),
            'corps': corps,
            'brut': b'',
            'erreur': f'HTTP {e.code} {e.reason}',
        }
    except Exception as e:
        return {
            'url': url,
            'ok': False,
            'http_status': None,
            'latence_s': round(time.time() - t0, 2),
            'octets': 0,
            'extrait': '',
            'corps': '',
            'brut': b'',
            'erreur': f'{type(e).__name__}: {e}',
        }


def sonder_gaia_dr4(cfg: ConfigDR4, opener: Callable = _ouvrir_url_defaut) -> dict:
    """Sonde réelle des miroirs ESA CDN77, ESA TAP, VizieR et GAVO pour Gaia DR4."""
    horodatage = dt.datetime.now(dt.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
    resultats = {
        'horodatage_utc': horodatage,
        'timeout_s': cfg.timeout_s,
        'cdn': [],
        'tap': [],
        'dr4_detecte': False,
        'nb_fichiers_gaia_source': 0,
    }

    cibles_cdn = [
        ('ESA CDN gdr4/_readme.txt', 'https://cdn.gea.esac.esa.int/Gaia/gdr4/_readme.txt'),
        ('ESA CDN gdr4/_catalogue_sizes.txt', 'https://cdn.gea.esac.esa.int/Gaia/gdr4/_catalogue_sizes.txt'),
        ('ESA CDN gdr4/GaiaSource/_MD5SUM.txt', 'https://cdn.gea.esac.esa.int/Gaia/gdr4/GaiaSource/_MD5SUM.txt'),
        ('ESA CDN gdr4/GaiaSourceWithRv/_MD5SUM.txt', 'https://cdn.gea.esac.esa.int/Gaia/gdr4/GaiaSourceWithRv/_MD5SUM.txt'),
        ('ESA CDN gdr4/BhTwoBodyOrbit/_MD5SUM.txt', 'https://cdn.gea.esac.esa.int/Gaia/gdr4/Performance_verification/BhTwoBodyOrbit/_MD5SUM.txt'),
        ('VizieR FTP I/360/', 'https://cdsarc.cds.unistra.fr/ftp/I/360/'),
        ('GAVO CDN gdr4/', 'https://gaia.ari.uni-heidelberg.de/data/gdr4/GaiaSource/'),
    ]
    for etiquette, url in cibles_cdn:
        r = _requete_http_sonde(url, timeout_s=cfg.timeout_s, opener=opener)
        corps = r.pop('corps', '')
        r.pop('brut', None)
        dr4_vu = False
        nb_fichiers = 0
        if r['ok'] and '<!DOCTYPE html>' not in corps[:120]:
            if url.endswith('_MD5SUM.txt'):
                entrees = parser_liste_sommes(corps)
                nb_fichiers = len(entrees)
                dr4_vu = nb_fichiers > 0
                if 'GaiaSource/' in url:
                    resultats['nb_fichiers_gaia_source'] = nb_fichiers
            elif 'Gaia DR4' in corps or 'gaia_source' in corps:
                dr4_vu = True
        r['etiquette'] = etiquette
        r['dr4_vu'] = dr4_vu
        if nb_fichiers:
            r['nb_fichiers'] = nb_fichiers
        if dr4_vu:
            resultats['dr4_detecte'] = True
        resultats['cdn'].append(r)

    for etiquette, base_tap in cfg.miroirs_tap:
        adql = (
            "SELECT TOP 25 schema_name, table_name, description "
            "FROM tap_schema.tables "
            "WHERE LOWER(table_name) LIKE '%dr4%' OR LOWER(schema_name) LIKE '%dr4%'"
        )
        qs = urllib.parse.urlencode({
            'REQUEST': 'doQuery',
            'LANG': 'ADQL',
            'FORMAT': 'json',
            'QUERY': adql,
        })
        url = base_tap.rstrip('/') + '/sync?' + qs
        r = _requete_http_sonde(url, timeout_s=cfg.timeout_s, opener=opener)
        corps = r.pop('corps', '')
        r.pop('brut', None)
        tables: list[str] = []
        if r['ok'] and corps:
            try:
                js = json.loads(corps)
                for row in js.get('data', []):
                    if len(row) >= 2:
                        tables.append(f'{row[0]}.{row[1]}')
            except Exception:
                pass
        r['etiquette'] = etiquette
        r['tables_dr4'] = tables
        r['dr4_vu'] = any('gaia' in t.lower() and 'dr4' in t.lower() for t in tables)
        if r['dr4_vu']:
            resultats['dr4_detecte'] = True
        resultats['tap'].append(r)

    return resultats


def _requete_tap_json(base_tap: str, adql: str, timeout_s: float, opener: Callable = _ouvrir_url_defaut) -> tuple[dict | None, str | None]:
    qs = urllib.parse.urlencode({
        'REQUEST': 'doQuery',
        'LANG': 'ADQL',
        'FORMAT': 'json',
        'QUERY': adql,
    })
    url = base_tap.rstrip('/') + '/sync?' + qs
    r = _requete_http_sonde(url, timeout_s=timeout_s, opener=opener)
    if not r['ok']:
        return None, r['erreur'] or f"HTTP {r['http_status']}"
    try:
        return json.loads(r['corps']), None
    except Exception as e:
        return None, f'JSON invalide : {e}'


def _cle_tri_bh(nom: str) -> tuple[int, int, str]:
    m = re.search(r'BH-?(\d+)', nom, re.IGNORECASE)
    if m:
        return (0, int(m.group(1)), nom)
    return (1, 9999, nom)


def extraire_trous_noirs_voparquet(
    donnees_parquet: bytes,
    *,
    md5_verifie: str = '',
    url_source: str = 'https://cdn.gea.esac.esa.int/Gaia/gdr4/Performance_verification/BhTwoBodyOrbit/data/BhTwoBodyOrbit.parquet',
    seulement_confirmes: bool = True,
) -> tuple[list[dict], dict]:
    """Extrait les trous noirs dormants depuis `BhTwoBodyOrbit.parquet` officiel ESA Gaia DR4."""
    import pyarrow.parquet as pq

    tb = pq.read_table(io.BytesIO(donnees_parquet))
    comptes_conf: dict[int, int] = {}
    objets: list[dict] = []

    for i in range(tb.num_rows):
        cl = tb['confidence_level'][i].as_py()
        if cl is not None:
            comptes_conf[int(cl)] = comptes_conf.get(int(cl), 0) + 1
        if seulement_confirmes and cl != 1:
            continue

        nom = tb['gaia_black_hole_name'][i].as_py()
        cid = tb['gaia_black_hole_candidate_id'][i].as_py() or ''
        sid = tb['source_id'][i].as_py()
        ra = tb['ra'][i].as_py()
        dec = tb['dec'][i].as_py()
        plx = tb['parallax'][i].as_py()
        plx_err = tb['parallax_error'][i].as_py() or 0.0
        zp = tb['tentative_parallax_bias'][i].as_py()
        m1 = tb['m1'][i].as_py()
        m2 = tb['m2'][i].as_py()
        m2_lo = tb['m2_lower'][i].as_py()
        m2_hi = tb['m2_upper'][i].as_py()
        period = tb['period'][i].as_py()
        ecc = tb['eccentricity'][i].as_py()
        notes = tb['notes'][i].as_py() or ''

        if not nom or ra is None or dec is None or plx is None or m2 is None:
            continue

        # Parallaxe corrigée par le biais officiel DR4 (`tentative_parallax_bias`) pour la distance en pc
        zp_val = float(zp) if zp is not None and math.isfinite(float(zp)) else 0.0
        plx_corr = float(plx) - zp_val
        if plx_corr <= 0:
            continue
        dist_pc = 1000.0 / plx_corr
        plx_lo = max(1e-6, plx_corr - float(plx_err))
        plx_hi = plx_corr + float(plx_err)
        dist_err_up = max(0.0, 1000.0 / plx_lo - dist_pc)
        dist_err_down = max(0.0, dist_pc - 1000.0 / plx_hi)

        m2_f = float(m2)
        if m2_lo is not None and m2_hi is not None:
            mass_err = 0.5 * (float(m2_hi) - float(m2_lo))
        else:
            mass_err = 0.0

        # Nom lisible « Gaia BH7 » (alias « Gaia-BH7 » et identifiants officiels)
        nom_propre = str(nom).replace('Gaia-BH', 'Gaia BH')
        p_txt = f'{float(period):.1f} j' if period is not None else '?'
        e_txt = f'{float(ecc):.2f}' if ecc is not None else '?'
        src_txt = (
            f'ESA Gaia DR4 PV BhTwoBodyOrbit (02/12/2026) : '
            f'{m2_f:.2f} ± {mass_err:.2f} M☉, {dist_pc:.1f} (+{dist_err_up:.1f}/−{dist_err_down:.1f}) pc, '
            f'P = {p_txt}, e = {e_txt} ; Gaia DR4 {sid}'
        )
        aliases = f'trou noir ; {nom} ; {cid} ; Gaia DR4 {sid}'

        objets.append({
            'name': nom_propre,
            'official_name': str(nom),
            'candidate_id': str(cid),
            'confidence_level': int(cl) if cl is not None else None,
            'source_id': int(sid),
            'ra_deg': float(ra),
            'dec_deg': float(dec),
            'parallax_mas': float(plx),
            'parallax_error_mas': float(plx_err),
            'tentative_parallax_bias_mas': zp_val,
            'parallax_corr_mas': plx_corr,
            'dist_pc': round(dist_pc, 2),
            'dist_err_up_pc': round(dist_err_up, 2),
            'dist_err_down_pc': round(dist_err_down, 2),
            'mass_sun': round(m2_f, 3),
            'mass_err_sun': round(mass_err, 3),
            'mass_lower_sun': round(float(m2_lo), 3) if m2_lo is not None else None,
            'mass_upper_sun': round(float(m2_hi), 3) if m2_hi is not None else None,
            'companion_mass_sun': round(float(m1), 3) if m1 is not None else None,
            'period_days': round(float(period), 3) if period is not None else None,
            'eccentricity': round(float(ecc), 4) if ecc is not None else None,
            'method': 'orbite astrométrique (Gaia DR4)',
            'source': src_txt,
            'search_aliases': aliases,
            'notes': str(notes),
        })

    objets.sort(key=lambda o: _cle_tri_bh(o['name']))
    resume = {
        'url_source': url_source,
        'md5_verifie': md5_verifie,
        'total_lignes_table': tb.num_rows,
        'repartition_confidence_level': {str(k): v for k, v in sorted(comptes_conf.items())},
        'nb_confirmes': len(objets),
    }
    return objets, resume


def ecrire_trous_noirs_tsv(objets: Sequence[dict], chemin_tsv: str) -> None:
    """Écrit `donnees/pc/gaia_dr4_bh.tsv` compatible avec `struct StellarHole` de `trous_noirs_catalogue.h`."""
    os.makedirs(os.path.dirname(os.path.abspath(chemin_tsv)), exist_ok=True)
    entete = (
        '# Trous noirs dormants confirmés Gaia DR4 (ESA Performance Verification BhTwoBodyOrbit, 2026-12-02)\n'
        '# Colonnes compatibles natif/src/trous_noirs_catalogue.h (StellarHole)\n'
        'name\tra_deg\tdec_deg\tdist_pc\tdist_err_up_pc\tdist_err_down_pc\tmass_sun\tmass_err_sun\tmethod\tsource\tsearch_aliases\n'
    )
    lignes = [entete]
    for o in objets:
        champs = [
            str(o['name']),
            f"{float(o['ra_deg']):.6f}",
            f"{float(o['dec_deg']):.6f}",
            f"{float(o['dist_pc']):.2f}",
            f"{float(o.get('dist_err_up_pc', 0.0)):.2f}",
            f"{float(o.get('dist_err_down_pc', 0.0)):.2f}",
            f"{float(o['mass_sun']):.3f}",
            f"{float(o.get('mass_err_sun', 0.0)):.3f}",
            str(o.get('method', 'orbite astrométrique (Gaia DR4)')),
            str(o['source']),
            str(o.get('search_aliases', f"trou noir ; Gaia DR4 {o.get('source_id', '')}")),
        ]
        lignes.append('\t'.join(c.replace('\t', ' ').replace('\n', ' ') for c in champs) + '\n')
    tmp = chemin_tsv + '.tmp'
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        f.writelines(lignes)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, chemin_tsv)


def recuperer_trous_noirs_dr4(
    cfg: ConfigDR4,
    *,
    sortie_json: str = os.path.join(RAW_DIR, 'gaia_dr4_bh.json'),
    sortie_tsv: str = os.path.join(PC_DIR, 'gaia_dr4_bh.tsv'),
    opener: Callable = _ouvrir_url_defaut,
) -> dict:
    """Récupère les trous noirs dormants confirmés Gaia DR4 depuis l'ESA CDN (`BhTwoBodyOrbit.parquet`) ou TAP.

    Règle de vérité : n'écrit `sortie_json` et `sortie_tsv` QUE si de vraies données publiées Gaia DR4
    contrôlées sont retournées.
    """
    rapport = {
        'horodatage_utc': dt.datetime.now(dt.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
        'cdn_bh': [],
        'miroirs_tap': [],
        'nb_objets': 0,
        'ecrit': False,
        'statut': '[À vérifier]',
    }

    objets_trouves: list[dict] = []
    source_reussie: str | None = None
    meta_source: dict = {}

    # 1. Voie officielle ESA CDN DR4 : Performance_verification/BhTwoBodyOrbit/
    for base in cfg.miroirs_bh_cdn:
        url_md5 = base.rstrip('/') + '/_MD5SUM.txt'
        r_md5 = _requete_http_sonde(url_md5, timeout_s=cfg.timeout_s, opener=opener)
        entrees = parser_liste_sommes(r_md5['corps']) if r_md5['ok'] and '<!DOCTYPE html>' not in r_md5['corps'][:120] else []
        entry = {'base': base, 'md5_ok': bool(entrees), 'erreur': r_md5['erreur']}
        if entrees:
            rel_pq, md5_attendu = entrees[0]
            url_pq = base.rstrip('/') + '/' + rel_pq
            r_pq = _requete_http_sonde(url_pq, timeout_s=cfg.timeout_s, opener=opener, max_octets=10_000_000)
            if r_pq['ok'] and r_pq['brut']:
                md5_obtenu = hashlib.md5(r_pq['brut']).hexdigest()
                if md5_obtenu.lower() != md5_attendu.lower():
                    entry['erreur'] = f'MD5 invalide : attendu {md5_attendu}, obtenu {md5_obtenu}'
                else:
                    objets_trouves, meta_source = extraire_trous_noirs_voparquet(
                        r_pq['brut'],
                        md5_verifie=md5_obtenu,
                        url_source=url_pq,
                        seulement_confirmes=True,
                    )
                    entry['md5_verifie'] = md5_obtenu
                    entry['resume'] = meta_source
                    if objets_trouves:
                        source_reussie = f'ESA CDN Gaia DR4 ({url_pq}, MD5 {md5_obtenu})'
                        rapport['cdn_bh'].append(entry)
                        break
            else:
                entry['erreur'] = r_pq['erreur'] or f"HTTP {r_pq['http_status']}"
        rapport['cdn_bh'].append(entry)

    # 2. Repli TAP (ESA / VizieR / GAVO) si CDN indisponible
    if not objets_trouves:
        adql_tables = (
            "SELECT TOP 50 schema_name, table_name, description "
            "FROM tap_schema.tables "
            "WHERE (LOWER(schema_name) LIKE '%gaiadr4%' OR LOWER(table_name) LIKE '%gaiadr4%' OR LOWER(table_name) LIKE '%gdr4%') "
            "AND (LOWER(table_name) LIKE '%bh%' OR LOWER(table_name) LIKE '%black%' OR LOWER(table_name) LIKE '%compact%' "
            "     OR LOWER(description) LIKE '%black hole%')"
        )
        adql_vizier = (
            "SELECT TOP 30 table_name, description "
            "FROM tap_schema.tables "
            "WHERE (LOWER(description) LIKE '%gaia dr4%' OR LOWER(description) LIKE '%gaiadr4%') "
            "AND (LOWER(description) LIKE '%black hole%' OR LOWER(description) LIKE '%dormant%' OR LOWER(description) LIKE '%compact%')"
        )
        candidates: list[tuple[str, str, str, str]] = []
        for etiquette, base_tap in cfg.miroirs_tap:
            q = adql_vizier if 'VizieR' in etiquette else adql_tables
            js, err = _requete_tap_json(base_tap, q, cfg.timeout_s, opener=opener)
            entry = {'miroir': etiquette, 'url': base_tap, 'erreur': err, 'tables': []}
            if js and isinstance(js.get('data'), list):
                for row in js['data']:
                    nom_tbl = row[0] if 'VizieR' in etiquette else f'{row[0]}.{row[1]}'
                    desc = row[-1] if row else ''
                    entry['tables'].append({'table': nom_tbl, 'description': str(desc)[:160]})
                    candidates.append((etiquette, base_tap, nom_tbl, str(desc)))
            rapport['miroirs_tap'].append(entry)

        for etiquette, base_tap, nom_tbl, desc in candidates:
            low = (nom_tbl + ' ' + desc).lower()
            if not any(k in low for k in ('bh', 'black', 'compact')):
                continue
            q_sel = f'SELECT TOP 200 * FROM "{nom_tbl}"' if '/' in nom_tbl else f'SELECT TOP 200 * FROM {nom_tbl}'
            js_rows, err = _requete_tap_json(base_tap, q_sel, cfg.timeout_s, opener=opener)
            if err or not js_rows or not js_rows.get('data'):
                continue
            meta_cols = [m.get('name', '').lower() for m in js_rows.get('metadata', [])]
            for row in js_rows['data']:
                d = dict(zip(meta_cols, row))
                ra = d.get('ra') or d.get('raj2000')
                dec = d.get('dec') or d.get('dej2000')
                mass = d.get('mass_bh') or d.get('m2') or d.get('mass_2') or d.get('mass')
                dist = d.get('distance') or d.get('dist_pc')
                plx = d.get('parallax')
                if dist is None and plx and float(plx) > 0:
                    dist = 1000.0 / float(plx)
                if ra is None or dec is None or mass is None or dist is None:
                    continue
                sid = d.get('source_id') or d.get('gaia_source_id') or ''
                name = d.get('name') or d.get('gaia_black_hole_name') or d.get('designation') or (f'Gaia DR4 BH ({sid})' if sid else '')
                if not name:
                    continue
                objets_trouves.append({
                    'name': str(name),
                    'source_id': str(sid),
                    'ra_deg': float(ra),
                    'dec_deg': float(dec),
                    'dist_pc': float(dist),
                    'dist_err_up_pc': float(d.get('dist_err_up_pc') or d.get('e_dist') or 0.0),
                    'dist_err_down_pc': float(d.get('dist_err_down_pc') or d.get('e_dist') or 0.0),
                    'mass_sun': float(mass),
                    'mass_err_sun': float(d.get('mass_err_sun') or d.get('e_mass') or d.get('e_m2') or 0.0),
                    'method': 'orbite astrométrique (Gaia DR4)',
                    'source': f'{etiquette} {nom_tbl} (Gaia DR4)',
                    'search_aliases': f'trou noir ; Gaia DR4 {sid}'.strip(),
                })
            if objets_trouves:
                source_reussie = f'{etiquette} ({nom_tbl})'
                break

    if objets_trouves:
        os.makedirs(os.path.dirname(os.path.abspath(sortie_json)), exist_ok=True)
        payload = {
            'horodatage_utc': rapport['horodatage_utc'],
            'source': source_reussie,
            'meta': meta_source,
            'objets': objets_trouves,
        }
        tmp_json = sortie_json + '.tmp'
        with open(tmp_json, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(payload, f, ensure_ascii=False, indent=2)
        os.replace(tmp_json, sortie_json)
        ecrire_trous_noirs_tsv(objets_trouves, sortie_tsv)
        rapport['nb_objets'] = len(objets_trouves)
        rapport['ecrit'] = True
        rapport['source'] = source_reussie
        rapport['fichiers'] = {'json': sortie_json, 'tsv': sortie_tsv}
        rapport['statut'] = '[Certain]'
    else:
        rapport['statut'] = '[À vérifier] Aucune table publiée de trous noirs Gaia DR4 retournée par les miroirs CDN/TAP'

    return rapport


# --------------------------------------------------------------------------- CLI

def construire_parseur() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(description='Pipeline Gaia DR4 reprenable, sonde miroirs et trous noirs dormants.')
    ap.add_argument('sortie', nargs='?', help='Dossier de sortie pour les fichiers Parquet zstd (mode téléchargement)')
    ap.add_argument('--sonde', action='store_true', help='Sonder réellement les miroirs ESA CDN / TAP / VizieR / GAVO')
    ap.add_argument('--trous-noirs', action='store_true', help='Récupérer les trous noirs dormants confirmés Gaia DR4')
    ap.add_argument('--avec-rv', action='store_true', help='Cibler GaiaSourceWithRv (84,3 M sources avec vitesse radiale, 29 Go)')
    ap.add_argument('--utiliser-zp-dr4', action='store_true', help='Utiliser la colonne DR4 tentative_parallax_bias avec repli --zp-mas')
    ap.add_argument('--simultanes', type=int, default=4, help='Nombre de téléchargements simultanés (défaut : 4)')
    ap.add_argument('--drive', help='Dossier Drive contenant les Parquet déjà archivés')
    ap.add_argument('--miroirs', nargs='+', help='Liste de miroirs CDN personnalisés')
    ap.add_argument('--zp-mas', type=float, default=ZP_PARALLAXE_DEFAUT_MAS, help='Point zéro parallaxe en mas (défaut : -0.017)')
    ap.add_argument('--min-libre-go', type=float, default=SEUIL_ESPACE_DISQUE_GO, help="Seuil strict d'espace libre en Go (défaut : 150)")
    ap.add_argument('--timeout', type=float, default=20.0, help='Timeout réseau par miroir en secondes (défaut : 20)')
    ap.add_argument('--limite', type=int, help='Nombre maximum de fichiers à traiter (pour essai partiel)')
    ap.add_argument('--json-sortie', help='Écrire le résultat de --sonde ou --trous-noirs en JSON à ce chemin')
    return ap


def main(argv: Sequence[str] | None = None) -> int:
    ap = construire_parseur()
    args = ap.parse_args(argv)

    if args.miroirs:
        miroirs_cdn = list(args.miroirs)
    elif args.avec_rv:
        miroirs_cdn = ['https://cdn.gea.esac.esa.int/Gaia/gdr4/GaiaSourceWithRv/']
    else:
        miroirs_cdn = list(MIROIRS_CDN_DEFAUT)

    cfg = ConfigDR4(
        miroirs_cdn=miroirs_cdn,
        zp_mas=args.zp_mas,
        utiliser_zp_dr4_colonne=args.utiliser_zp_dr4,
        min_libre_go=args.min_libre_go,
        timeout_s=args.timeout,
    )

    if args.sonde:
        res = sonder_gaia_dr4(cfg)
        print(json.dumps(res, ensure_ascii=False, indent=2), flush=True)
        if args.json_sortie:
            with open(args.json_sortie, 'w', encoding='utf-8', newline='\n') as f:
                json.dump(res, f, ensure_ascii=False, indent=2)
        return 0

    if args.trous_noirs:
        res = recuperer_trous_noirs_dr4(cfg)
        print(json.dumps(res, ensure_ascii=False, indent=2), flush=True)
        if args.json_sortie:
            with open(args.json_sortie, 'w', encoding='utf-8', newline='\n') as f:
                json.dump(res, f, ensure_ascii=False, indent=2)
        return 0

    if not args.sortie:
        ap.error('Indiquer un dossier de sortie, ou utiliser --sonde / --trous-noirs')

    res = executer_migration(args.sortie, cfg, simultanes=args.simultanes, drive=args.drive, limite=args.limite)
    print(json.dumps(res, ensure_ascii=False, indent=2), flush=True)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
