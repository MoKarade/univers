#!/usr/bin/env python3
"""Tableau de bord de santé global du projet « Univers » (100 % lecture seule, < 3 s, 0 GPU actif).

Vérifie la fiabilité et la durabilité des 6 étages du projet :
  1. Dépôt Git (branche appli-pc, propreté, synchro origin/appli-pc, >= 69 branches locales)
  2. Application PC (donnees/pc/ : exécutables, shaders .spv, liens physiques NTFS, catalogues 2026)
  3. Film 20 M (C:\\tmp\\natif\\vingt-fin : intégrité ZIP reprise.npz sans charger 2,3 Go en RAM, journal, avancement, processus)
  4. Gaia DR4 & Stockage (espace libre C: / G:, donnees/raw/gaia_dr4_bh.json, avancement Gaia DR4)
  5. Web / Mobile & Accès à distance (pipeline/web_bridge/, /health pont 8765, tunnel cloudflared, zéro secret/token dans Git)
  6. Sécurité GPU & Pause (C:/tmp/natif/pause_carte.txt libre/auto/web-live/manuelle, lecture seule nvidia-smi)

Usage :
  python pipeline/sante_univers.py
  python pipeline/sante_univers.py --json
  python pipeline/sante_univers.py --strict
"""
from __future__ import annotations

import argparse
import ctypes
import dataclasses
import datetime as dt
import io
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request
import zipfile
from typing import Any

if hasattr(sys.stdout, 'reconfigure'):
    sys.stdout.reconfigure(encoding='utf-8')

OK = 'OK'
ATTENTION = 'ATTENTION'
ALERTE = 'ALERTE'

_GRAVITE = {OK: 0, ATTENTION: 1, ALERTE: 2}

CLES_REPRISE_ATTENDUES = (
    't.npy', 'pos.npy', 'vel.npy', 'm.npy', 'eps.npy',
    'kind.npy', 'gid.npy', 'h_gaz.npy', 'naissance.npy', 'age0.npy',
)

# Motifs de secrets / clés privées / tokens / e-mails personnels interdits en clair dans le dépôt
_MOTIFS_SECRETS = (
    (re.compile(r'-----BEGIN [A-Z ]*PRIVATE KEY-----'), 'clé privée PEM'),
    (re.compile(r'"private_key"\s*:\s*"[^"]{20,}"'), 'clé privée JSON service account'),
    (re.compile(r'\bAIza[0-9A-Za-z_-]{25,}\b'), 'clé API Google/Firebase'),
    (re.compile(r'\beyJhIjoi[A-Za-z0-9+/=_-]{40,}\b'), 'token Cloudflare Tunnel'),
    (re.compile(r'--token\s+eyJ[A-Za-z0-9+/=_-]{24,}'), 'token Cloudflare en ligne de commande'),
    (re.compile(r'\b[A-Za-z0-9._%+-]+@(?:gmail|googlemail|outlook|hotmail|live|icloud|yahoo|proton|protonmail)\.[a-z]{2,}\b', re.I), 'adresse e-mail personnelle'),
)


@dataclasses.dataclass
class ConfigSante:
    repo_dir: pathlib.Path
    pc_dir: pathlib.Path
    vingt_fin_dir: pathlib.Path
    tmp_natif_dir: pathlib.Path
    pause_file: pathlib.Path
    disque_c: str = 'C:/'
    disque_g: str = 'G:/'
    seuil_c_alerte_go: float = 80.0
    seuil_c_attention_go: float = 150.0
    seuil_g_attention_go: float = 50.0
    min_branches: int = 69
    min_shaders: int = 38
    min_hardlinks: int = 256
    min_dr4_bh: int = 26
    seuil_temp_attention_c: float = 83.0
    seuil_temp_alerte_c: float = 88.0
    check_git: bool = True
    check_nvidia: bool = True
    check_hardlinks: bool = True
    check_web_live: bool = True
    web_bridge_health_url: str = 'http://127.0.0.1:8765/health'
    cible_film_ga: float = 10.0


def config_par_defaut() -> ConfigSante:
    repo = pathlib.Path(__file__).resolve().parent.parent
    pc_env = os.environ.get('UNIVERS_PC_DIR', '').strip()
    pc_dir = pathlib.Path(pc_env) if pc_env else (repo / 'donnees' / 'pc')
    tmp_natif = pathlib.Path('C:/tmp/natif')
    return ConfigSante(
        repo_dir=repo,
        pc_dir=pc_dir,
        vingt_fin_dir=tmp_natif / 'vingt-fin',
        tmp_natif_dir=tmp_natif,
        pause_file=tmp_natif / 'pause_carte.txt',
    )


def _pire(*statuts: str) -> str:
    return max(statuts, key=lambda s: _GRAVITE.get(s, 0)) if statuts else OK


def _run_ro(cmd: list[str], cwd: pathlib.Path | None = None, timeout: float = 3.0) -> tuple[int, str, str]:
    try:
        p = subprocess.run(
            cmd,
            cwd=str(cwd) if cwd else None,
            capture_output=True,
            text=True,
            encoding='utf-8',
            errors='replace',
            timeout=timeout,
        )
        return p.returncode, p.stdout, p.stderr
    except (OSError, subprocess.TimeoutExpired) as exc:
        return -1, '', str(exc)


def _pid_vivant(pid: int) -> bool:
    """Vérifie en < 1 ms si un PID existe encore (lecture seule, sans lancer PowerShell/WMIC)."""
    if pid <= 0:
        return False
    if os.name == 'nt':
        PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
        STILL_ACTIVE = 259
        kernel32 = ctypes.windll.kernel32
        handle = kernel32.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, int(pid))
        if not handle:
            # Accès refusé (erreur 5) signifie que le processus existe mais appartient à un autre contexte
            return ctypes.get_last_error() == 5
        try:
            code = ctypes.c_ulong(0)
            if kernel32.GetExitCodeProcess(handle, ctypes.byref(code)):
                return code.value == STILL_ACTIVE
            return True
        finally:
            kernel32.CloseHandle(handle)
    try:
        os.kill(pid, 0)
        return True
    except ProcessLookupError:
        return False
    except PermissionError:
        return True


def _lire_pid_fichier(path: pathlib.Path) -> tuple[int | None, bool]:
    if not path.is_file():
        return None, False
    try:
        txt = path.read_text(encoding='utf-8', errors='replace').strip()
        m = re.search(r'\d+', txt)
        if not m:
            return None, False
        pid = int(m.group(0))
        return pid, _pid_vivant(pid)
    except OSError:
        return None, False


def verifier_reprise_npz(path: pathlib.Path) -> dict[str, Any]:
    """Vérifie l'intégrité ZIP et la présence des 10 tableaux .npy sans charger les 2,3 Go en RAM."""
    res: dict[str, Any] = {
        'existe': path.is_file(),
        'taille_octets': 0,
        'zip_valide': False,
        'cles_manquantes': list(CLES_REPRISE_ATTENDUES),
        't_ga': None,
        'erreur': None,
    }
    if not path.is_file():
        res['erreur'] = 'fichier absent'
        return res
    try:
        res['taille_octets'] = path.stat().st_size
        if res['taille_octets'] < 128 or not zipfile.is_zipfile(path):
            res['erreur'] = 'en-tête ZIP invalide ou fichier tronqué'
            return res
        with zipfile.ZipFile(path, 'r') as zf:
            noms = set(zf.namelist())
            manquantes = [k for k in CLES_REPRISE_ATTENDUES if k not in noms]
            res['cles_manquantes'] = manquantes
            res['zip_valide'] = len(manquantes) == 0
            if 't.npy' in noms:
                info = zf.getinfo('t.npy')
                if info.file_size <= 4096:
                    raw = zf.read('t.npy')
                    res['t_ga'] = _lire_scalaire_npy(raw)
    except (OSError, zipfile.BadZipFile, ValueError) as exc:
        res['erreur'] = str(exc)
        res['zip_valide'] = False
    return res


def _lire_scalaire_npy(raw: bytes) -> float | None:
    """Lit un scalaire float32/float64 depuis un petit fichier .npy sans dépendre de NumPy."""
    if not raw.startswith(b'\x93NUMPY') or len(raw) < 12:
        return None
    try:
        import struct
        major = raw[6]
        if major == 1:
            hlen = struct.unpack('<H', raw[8:10])[0]
            hstart = 10
        elif major in (2, 3):
            hlen = struct.unpack('<I', raw[8:12])[0]
            hstart = 12
        else:
            return None
        header = raw[hstart:hstart + hlen].decode('latin1')
        data = raw[hstart + hlen:]
        if "'<f8'" in header or '"<f8"' in header:
            return float(struct.unpack('<d', data[:8])[0]) if len(data) >= 8 else None
        if "'<f4'" in header or '"<f4"' in header:
            return float(struct.unpack('<f', data[:4])[0]) if len(data) >= 4 else None
    except Exception:
        return None
    return None


def analyser_pause(path: pathlib.Path) -> dict[str, Any]:
    """Interprète C:/tmp/natif/pause_carte.txt : libre, pause auto (`auto:...`) ou pause manuelle."""
    if not path.exists():
        return {'mode': 'libre', 'raison': '', 'horodatage': '', 'brut': ''}
    try:
        brut = path.read_text(encoding='utf-8', errors='replace').strip()
    except OSError as exc:
        return {'mode': 'manuelle', 'raison': f'illisible ({exc})', 'horodatage': '', 'brut': ''}
    premiere = brut.splitlines()[0].strip() if brut else ''
    if premiere.lower().startswith('auto:'):
        corps = premiere[5:].strip()
        if '|' in corps:
            raison, horo = corps.split('|', 1)
        else:
            raison, horo = corps, ''
        return {'mode': 'auto', 'raison': raison.strip(), 'horodatage': horo.strip(), 'brut': brut}
    return {'mode': 'manuelle', 'raison': premiere or 'posée par l’utilisateur', 'horodatage': '', 'brut': brut}


def verifier_git(cfg: ConfigSante) -> dict[str, Any]:
    details: dict[str, Any] = {}
    notes: list[str] = []
    statut = OK
    if not cfg.check_git:
        return {'id': 'git', 'titre': 'Dépôt Git', 'statut': OK, 'resume': 'contrôle désactivé', 'details': details, 'notes': notes}

    rc, out, err = _run_ro(['git', 'rev-parse', '--abbrev-ref', 'HEAD'], cwd=cfg.repo_dir)
    if rc != 0:
        return {'id': 'git', 'titre': 'Dépôt Git', 'statut': ALERTE, 'resume': f'dépôt Git inaccessible ({err.strip()})', 'details': details, 'notes': ['git rev-parse a échoué']}
    branche = out.strip()
    details['branche'] = branche
    if branche != 'appli-pc':
        statut = _pire(statut, ATTENTION)
        notes.append(f'branche active « {branche} » (attendue : appli-pc)')

    rc_st, out_st, _ = _run_ro(['git', 'status', '--porcelain'], cwd=cfg.repo_dir)
    modifs = [l for l in out_st.splitlines() if l.strip()] if rc_st == 0 else []
    details['arbre_propre'] = len(modifs) == 0
    details['fichiers_modifies'] = len(modifs)
    if modifs:
        statut = _pire(statut, ATTENTION)
        notes.append(f'{len(modifs)} fichier(s) modifié(s) ou non suivi(s)')

    rc_br, out_br, _ = _run_ro(['git', 'branch', '--list'], cwd=cfg.repo_dir)
    nb_branches = len([l for l in out_br.splitlines() if l.strip()]) if rc_br == 0 else 0
    details['nb_branches_locales'] = nb_branches
    if nb_branches < cfg.min_branches:
        statut = _pire(statut, ALERTE)
        notes.append(f'seulement {nb_branches} branches locales (< {cfg.min_branches} attendues)')

    rc_sync, out_sync, _ = _run_ro(['git', 'rev-list', '--left-right', '--count', 'HEAD...origin/appli-pc'], cwd=cfg.repo_dir)
    if rc_sync == 0 and len(out_sync.split()) == 2:
        ahead, behind = (int(x) for x in out_sync.split())
        details['avance_origin'] = ahead
        details['retard_origin'] = behind
        if ahead > 0 or behind > 0:
            statut = _pire(statut, ATTENTION)
            notes.append(f'écart avec origin/appli-pc : +{ahead} / -{behind} commit(s)')
    else:
        details['avance_origin'] = None
        details['retard_origin'] = None
        statut = _pire(statut, ATTENTION)
        notes.append('origin/appli-pc introuvable')

    propre_txt = 'propre' if details['arbre_propre'] else f"{details['fichiers_modifies']} modif."
    sync_txt = 'synchro' if details.get('avance_origin') == 0 and details.get('retard_origin') == 0 else f"+{details.get('avance_origin', '?')}/-{details.get('retard_origin', '?')}"
    resume = f'{branche} ({propre_txt}, {sync_txt}, {nb_branches} branches locales)'
    return {'id': 'git', 'titre': 'Dépôt Git', 'statut': statut, 'resume': resume, 'details': details, 'notes': notes}


def verifier_pc(cfg: ConfigSante) -> dict[str, Any]:
    pc = cfg.pc_dir
    details: dict[str, Any] = {'dossier': str(pc)}
    notes: list[str] = []
    statut = OK

    if not pc.is_dir():
        return {'id': 'pc', 'titre': 'Application PC', 'statut': ALERTE, 'resume': f'dossier absent : {pc}', 'details': details, 'notes': ['dossier donnees/pc introuvable']}

    exes_info: dict[str, Any] = {}
    for exe in ('UniversPC.exe', 'univers.exe'):
        p = pc / exe
        if p.is_file():
            st = p.stat()
            exes_info[exe] = {
                'existe': True,
                'taille_octets': st.st_size,
                'maj': dt.datetime.fromtimestamp(st.st_mtime).strftime('%Y-%m-%d %H:%M'),
            }
        else:
            exes_info[exe] = {'existe': False}
            statut = _pire(statut, ALERTE)
            notes.append(f'{exe} manquant')
    details['executables'] = exes_info

    spv_dir = pc / 'spv'
    spv_files = list(spv_dir.glob('*.spv')) if spv_dir.is_dir() else list(pc.rglob('*.spv'))
    details['nb_shaders_spv'] = len(spv_files)
    if len(spv_files) < cfg.min_shaders:
        statut = _pire(statut, ALERTE)
        notes.append(f'{len(spv_files)} shaders .spv (< {cfg.min_shaders} attendus)')

    hlinks = 0
    if cfg.check_hardlinks:
        for p in pc.rglob('*'):
            if p.is_file():
                try:
                    if os.stat(p).st_nlink > 1:
                        hlinks += 1
                except OSError:
                    pass
        details['liens_physiques_ntfs'] = hlinks
        if hlinks < cfg.min_hardlinks:
            statut = _pire(statut, ALERTE)
            notes.append(f'liens physiques NTFS = {hlinks} (< {cfg.min_hardlinks})')
    else:
        details['liens_physiques_ntfs'] = None

    requis = ('asteroides.bin', 'histoire_paire_fin_v17.json', 'gaia_dr4_bh.tsv', 'film_dossier.txt')
    fichiers_info: dict[str, Any] = {}
    for nom in requis:
        p = pc / nom
        ok_f = p.is_file() and p.stat().st_size > 0
        fichiers_info[nom] = {'existe': ok_f, 'taille_octets': p.stat().st_size if p.is_file() else 0}
        if not ok_f:
            statut = _pire(statut, ALERTE)
            notes.append(f'{nom} manquant ou vide')
    details['fichiers_cles'] = fichiers_info

    dr4_path = pc / 'gaia_dr4_bh.tsv'
    nb_bh = 0
    if dr4_path.is_file():
        lignes = [l for l in dr4_path.read_text(encoding='utf-8', errors='replace').splitlines() if l.strip() and not l.lstrip().startswith('#')]
        nb_bh = max(0, len(lignes) - 1) if lignes else 0
    details['nb_trous_noirs_dr4'] = nb_bh
    if nb_bh < cfg.min_dr4_bh:
        statut = _pire(statut, ALERTE)
        notes.append(f'gaia_dr4_bh.tsv : {nb_bh} trous noirs (< {cfg.min_dr4_bh} attendus)')

    fd_path = pc / 'film_dossier.txt'
    if fd_path.is_file():
        details['film_dossier'] = fd_path.read_text(encoding='utf-8', errors='replace').strip()

    maj_exe = exes_info.get('UniversPC.exe', {}).get('maj', '?')
    hl_txt = f'{hlinks} liens NTFS' if cfg.check_hardlinks else 'liens ignorés'
    resume = f'UniversPC.exe ({maj_exe}), {len(spv_files)} shaders, {hl_txt}, {nb_bh} BH DR4'
    return {'id': 'pc', 'titre': 'Application PC', 'statut': statut, 'resume': resume, 'details': details, 'notes': notes}


def verifier_film_20m(cfg: ConfigSante) -> dict[str, Any]:
    vf = cfg.vingt_fin_dir
    details: dict[str, Any] = {'dossier': str(vf)}
    notes: list[str] = []
    statut = OK

    rep = vf / 'film' / 'reprise.npz'
    rep_info = verifier_reprise_npz(rep)
    details['reprise'] = rep_info
    details['reprise_prev_existe'] = (vf / 'film' / 'reprise.prev.npz').is_file()
    if not rep_info['existe'] or not rep_info['zip_valide']:
        statut = _pire(statut, ALERTE)
        notes.append(f"reprise.npz invalide ({rep_info.get('erreur') or 'clés manquantes: ' + ','.join(rep_info['cles_manquantes'])})")

    # Dernière date dans journal.txt (lecture des 64 derniers ko seulement)
    jpath = vf / 'journal.txt'
    t_journal: float | None = None
    if jpath.is_file():
        try:
            sz = jpath.stat().st_size
            with open(jpath, 'rb') as f:
                if sz > 65536:
                    f.seek(sz - 65536)
                tail = f.read().decode('utf-8', errors='replace')
            matches = re.findall(r'\bt\s*=\s*\+?(-?\d+(?:\.\d+)?)\s*Ga\b', tail)
            if matches:
                t_journal = float(matches[-1])
        except OSError as exc:
            notes.append(f'journal.txt illisible ({exc})')
    else:
        statut = _pire(statut, ATTENTION)
        notes.append('journal.txt absent')

    t_atteint = t_journal if t_journal is not None else rep_info.get('t_ga')
    pct = round(max(0.0, min(100.0, (t_atteint / cfg.cible_film_ga) * 100.0)), 2) if t_atteint is not None else None
    details['t_journal_ga'] = t_journal
    details['t_atteint_ga'] = t_atteint
    details['pct_vers_10ga'] = pct

    # Fraîcheur de donnees/pc/avancement/groupe_local.txt
    av_path = cfg.pc_dir / 'avancement' / 'groupe_local.txt'
    av_info: dict[str, Any] = {'existe': av_path.is_file()}
    if av_path.is_file():
        kv: dict[str, str] = {}
        for l in av_path.read_text(encoding='utf-8', errors='replace').splitlines():
            if '=' in l:
                k, v = l.split('=', 1)
                kv[k.strip()] = v.strip()
        age_min = (time.time() - av_path.stat().st_mtime) / 60.0
        av_info.update({
            'etat': kv.get('etat', ''),
            'maj': kv.get('maj', ''),
            'age_min': round(age_min, 1),
            'detail': kv.get('detail', ''),
        })
        if kv.get('etat', '').lower() == 'en cours' and age_min > 120.0:
            statut = _pire(statut, ATTENTION)
            notes.append(f'avancement/groupe_local.txt non mis à jour depuis {age_min:.0f} min')
    else:
        statut = _pire(statut, ATTENTION)
        notes.append('avancement/groupe_local.txt absent')
    details['avancement'] = av_info

    # Détection rapide des processus actifs (fichiers PID en lecture seule)
    pid_lanceur, lanceur_actif = _lire_pid_fichier(vf / 'lanceur.pid')
    pid_veilleur, veilleur_actif = _lire_pid_fichier(vf / 'reprise_veilleur.pid')
    pid_gardien, gardien_actif = _lire_pid_fichier(cfg.tmp_natif_dir / 'gardien_univers.pid')
    details['processus'] = {
        'lanceur_pid': pid_lanceur,
        'lanceur_actif': lanceur_actif,
        'veilleur_pid': pid_veilleur,
        'veilleur_actif': veilleur_actif,
        'gardien_pid': pid_gardien,
        'gardien_actif': gardien_actif,
    }
    if not lanceur_actif and not veilleur_actif and (t_atteint is None or t_atteint < cfg.cible_film_ga - 0.01):
        statut = _pire(statut, ATTENTION)
        notes.append('calcul 20 M non actif (ni lanceur ni veilleur vivant)')

    t_txt = f'+{t_atteint:.3f} Ga ({pct:.1f} %)' if (t_atteint is not None and pct is not None) else 'date inconnue'
    rep_txt = 'reprise.npz OK' if rep_info['zip_valide'] else 'reprise.npz CORROMPU'
    proc_txt = 'calcul actif' if (lanceur_actif or veilleur_actif) else 'calcul arrêté'
    gard_txt = 'gardien actif' if gardien_actif else 'gardien inactif'
    resume = f'{t_txt}, {rep_txt}, {proc_txt}, {gard_txt}'
    return {'id': 'film_20m', 'titre': 'Film 20 M', 'statut': statut, 'resume': resume, 'details': details, 'notes': notes}


def verifier_gaia_stockage(cfg: ConfigSante) -> dict[str, Any]:
    details: dict[str, Any] = {}
    notes: list[str] = []
    statut = OK

    try:
        du_c = shutil.disk_usage(cfg.disque_c)
        c_libre_go = round(du_c.free / 1e9, 1)
        details['c_libre_go'] = c_libre_go
        if c_libre_go < cfg.seuil_c_alerte_go:
            statut = _pire(statut, ALERTE)
            notes.append(f'disque C: critique ({c_libre_go} Go libres < {cfg.seuil_c_alerte_go} Go)')
        elif c_libre_go < cfg.seuil_c_attention_go:
            statut = _pire(statut, ATTENTION)
            notes.append(f'disque C: sous le seuil confort ({c_libre_go} Go < {cfg.seuil_c_attention_go} Go)')
    except OSError as exc:
        details['c_libre_go'] = None
        statut = _pire(statut, ALERTE)
        notes.append(f'disque C: illisible ({exc})')

    if os.path.exists(cfg.disque_g):
        try:
            du_g = shutil.disk_usage(cfg.disque_g)
            g_libre_go = round(du_g.free / 1e9, 1)
            details['g_libre_go'] = g_libre_go
            if g_libre_go < cfg.seuil_g_attention_go:
                statut = _pire(statut, ATTENTION)
                notes.append(f'disque G: bas ({g_libre_go} Go libres < {cfg.seuil_g_attention_go} Go)')
        except OSError:
            details['g_libre_go'] = None
    else:
        details['g_libre_go'] = None

    raw_dr4 = cfg.repo_dir / 'donnees' / 'raw' / 'gaia_dr4_bh.json'
    details['gaia_dr4_bh_json'] = raw_dr4.is_file()
    if not raw_dr4.is_file():
        statut = _pire(statut, ATTENTION)
        notes.append('donnees/raw/gaia_dr4_bh.json absent')

    av_dr4 = cfg.pc_dir / 'avancement' / 'gaia_dr4.txt'
    details['avancement_gaia_dr4'] = av_dr4.is_file()
    if av_dr4.is_file():
        details['avancement_gaia_dr4_texte'] = av_dr4.read_text(encoding='utf-8', errors='replace').strip()[:200]

    g_txt = f"G: {details['g_libre_go']} Go" if details.get('g_libre_go') is not None else 'G: non monté'
    dr4_txt = 'gaia_dr4_bh.json présent' if details['gaia_dr4_bh_json'] else 'gaia_dr4_bh.json absent'
    resume = f"C: {details.get('c_libre_go', '?')} Go libres, {g_txt}, {dr4_txt}"
    return {'id': 'gaia_stockage', 'titre': 'Gaia DR4 & Stockage', 'statut': statut, 'resume': resume, 'details': details, 'notes': notes}


def _interroger_web_health(url: str, timeout: float = 0.35) -> dict[str, Any]:
    """Interroge en lecture seule l'endpoint local `/health` du pont web Univers (timeout court)."""
    if not url:
        return {'actif': False, 'http_status': None, 'erreur': 'url vide'}
    req = urllib.request.Request(url, method='GET')
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            status = getattr(resp, 'status', 200)
            corps = resp.read(16384).decode('utf-8', errors='replace')
            data = json.loads(corps)
            if not isinstance(data, dict):
                return {'actif': False, 'http_status': status, 'erreur': 'réponse JSON non objet'}
            return {
                'actif': bool(data.get('ok', False)),
                'http_status': status,
                'engine_running': bool(data.get('engine_running', False)),
                'clients': int(data.get('clients', 0) or 0),
                'pause_owner': data.get('pause_owner'),
                'idle_seconds': data.get('idle_seconds'),
                'ok_champ': data.get('ok'),
            }
    except (OSError, urllib.error.URLError, ValueError, TimeoutError) as exc:
        return {'actif': False, 'http_status': None, 'erreur': str(exc)}


def _detecter_cloudflared(tmp_natif_dir: pathlib.Path, check_live: bool = True) -> dict[str, Any]:
    """Détecte si un processus `cloudflared` est actif (via fichiers PID puis tasklist lecture seule)."""
    for nom_pid in ('cloudflared_univers.pid', 'cloudflared.pid', 'tunnel_univers.pid'):
        pid, vivant = _lire_pid_fichier(tmp_natif_dir / nom_pid)
        if vivant:
            return {'actif': True, 'pid': pid, 'source': nom_pid}
    if check_live and os.name == 'nt':
        rc, out, _ = _run_ro(['tasklist', '/FI', 'IMAGENAME eq cloudflared.exe', '/FO', 'CSV', '/NH'], timeout=1.5)
        if rc == 0:
            for ligne in out.splitlines():
                l = ligne.strip()
                if l.lower().startswith('"cloudflared.exe"'):
                    champs = [c.strip('"') for c in l.split('","')]
                    pid_val = int(champs[1]) if len(champs) >= 2 and champs[1].isdigit() else None
                    return {'actif': True, 'pid': pid_val, 'source': 'tasklist'}
    return {'actif': False, 'pid': None, 'source': None}


def verifier_web_firebase(cfg: ConfigSante) -> dict[str, Any]:
    repo = cfg.repo_dir
    details: dict[str, Any] = {}
    notes: list[str] = []
    statut = OK

    # 1. Fichiers de la nouvelle architecture Web/Mobile live (`pipeline/web_bridge/`)
    requis_bridge = (
        repo / 'pipeline' / 'web_bridge' / 'serveur_univers.py',
        repo / 'pipeline' / 'web_bridge' / 'client.html',
        repo / 'pipeline' / 'web_bridge' / 'lancer_tunnel_univers.ps1',
    )
    manquants: list[str] = []
    for p in requis_bridge:
        if not p.is_file():
            manquants.append(str(p.relative_to(repo)).replace('\\', '/'))
    details['web_bridge_fichiers_manquants'] = manquants
    details['fichiers_manquants'] = list(manquants)
    if manquants:
        statut = _pire(statut, ALERTE)
        notes.append('web_bridge manquant(s) : ' + ', '.join(manquants))

    # Info optionnelle sur l'archive HTML hors-ligne (si construite localement)
    dist_html = repo / 'dist' / 'index.html'
    details['dist_index_ko'] = round(dist_html.stat().st_size / 1024.0, 1) if dist_html.is_file() else 0.0

    # 2. État en direct du pont web local (http://127.0.0.1:8765/health) et du tunnel cloudflared
    if cfg.check_web_live:
        pont = _interroger_web_health(cfg.web_bridge_health_url, timeout=0.35)
        cf = _detecter_cloudflared(cfg.tmp_natif_dir, check_live=True)
    else:
        pont = {'actif': False, 'http_status': None, 'erreur': 'contrôle désactivé'}
        cf = _detecter_cloudflared(cfg.tmp_natif_dir, check_live=False)
    details['pont_web'] = pont
    details['cloudflared'] = cf

    if pont.get('http_status') == 200 and not pont.get('actif'):
        statut = _pire(statut, ALERTE)
        notes.append('pont web /health répond ok=false')

    # 3. Contrôle zéro secret / token Cloudflare / e-mail personnel codé en dur dans le dépôt
    fuites: list[str] = []
    a_scanner: list[pathlib.Path] = []
    for dossier, ignores in (
        (repo / 'pipeline' / 'web_bridge', {'test_web_bridge.py'}),
        (repo / 'infra', {'test_firebase_config.py'}),
    ):
        if dossier.is_dir():
            for p in sorted(dossier.rglob('*')):
                if p.is_file() and p.name not in ignores:
                    a_scanner.append(p)
    dep_yml = repo / '.github' / 'workflows' / 'deployer.yml'
    if dep_yml.is_file():
        a_scanner.append(dep_yml)

    for p in a_scanner:
        try:
            txt = p.read_text(encoding='utf-8', errors='replace')
        except OSError:
            continue
        for regex, libelle in _MOTIFS_SECRETS:
            for m in regex.finditer(txt):
                val = m.group(0).lower()
                if 'example.invalid' in val or 'exemple@' in val:
                    continue
                fuites.append(f'{p.name}: {libelle}')
                break
    details['fuites_secrets'] = fuites
    if fuites:
        statut = _pire(statut, ALERTE)
        notes.append('secret/token détecté : ' + '; '.join(fuites))

    if pont.get('actif'):
        moteur_txt = 'moteur actif' if pont.get('engine_running') else 'moteur repos'
        pont_txt = f"pont 8765 actif ({pont.get('clients', 0)} client, {moteur_txt})"
    else:
        pont_txt = 'pont 8765 arrêté'
    cf_txt = f"cloudflared actif (PID {cf['pid']})" if cf.get('actif') and cf.get('pid') else ('cloudflared actif' if cf.get('actif') else 'cloudflared inactif')
    resume = f"web_bridge {'OK' if not manquants else 'incomplet'}, {pont_txt}, {cf_txt}, {len(fuites)} secret/token"
    return {'id': 'web_firebase', 'titre': 'Web / Mobile & Accès à distance', 'statut': statut, 'resume': resume, 'details': details, 'notes': notes}


def verifier_gpu_pause(cfg: ConfigSante) -> dict[str, Any]:
    details: dict[str, Any] = {}
    notes: list[str] = []
    statut = OK

    pause = analyser_pause(cfg.pause_file)
    details['pause'] = pause
    if pause['mode'] == 'manuelle':
        statut = _pire(statut, ATTENTION)
        notes.append(f"pause manuelle active ({pause['raison']})")
    elif pause['mode'] == 'auto':
        notes.append(f"pause automatique active ({pause['raison']})")

    gpu_info: dict[str, Any] = {'disponible': False}
    if cfg.check_nvidia:
        rc, out, err = _run_ro(
            ['nvidia-smi', '--query-gpu=name,temperature.gpu,memory.used,memory.total,utilization.gpu', '--format=csv,noheader,nounits'],
            timeout=2.5,
        )
        if rc == 0 and out.strip():
            parts = [x.strip() for x in out.strip().splitlines()[0].split(',')]
            if len(parts) >= 5:
                try:
                    temp_c = float(parts[1])
                    mem_used = float(parts[2])
                    mem_tot = float(parts[3])
                    util = float(parts[4])
                    gpu_info = {
                        'disponible': True,
                        'nom': parts[0],
                        'temperature_c': round(temp_c, 1),
                        'vram_utilisee_mo': round(mem_used, 0),
                        'vram_totale_mo': round(mem_tot, 0),
                        'utilisation_pct': round(util, 0),
                    }
                    if temp_c >= cfg.seuil_temp_alerte_c:
                        statut = _pire(statut, ALERTE)
                        notes.append(f'température GPU critique : {temp_c:.1f} °C (>= {cfg.seuil_temp_alerte_c} °C)')
                    elif temp_c > cfg.seuil_temp_attention_c:
                        statut = _pire(statut, ATTENTION)
                        notes.append(f'température GPU élevée : {temp_c:.1f} °C (> {cfg.seuil_temp_attention_c} °C)')
                except ValueError:
                    gpu_info['erreur'] = f'sortie inattendue: {out.strip()}'
        else:
            gpu_info['erreur'] = err.strip() or 'nvidia-smi indisponible'
    details['gpu'] = gpu_info

    pause_txt = f"pause {pause['mode']}" if pause['mode'] != 'libre' else 'libre'
    if gpu_info.get('disponible'):
        gpu_txt = f"{gpu_info['nom']} {gpu_info['temperature_c']} °C, VRAM {int(gpu_info['vram_utilisee_mo'])}/{int(gpu_info['vram_totale_mo'])} Mo ({int(gpu_info['utilisation_pct'])} %)"
    else:
        gpu_txt = 'GPU non interrogé'
    resume = f'{pause_txt} | {gpu_txt}'
    return {'id': 'gpu_pause', 'titre': 'Sécurité GPU & Pause', 'statut': statut, 'resume': resume, 'details': details, 'notes': notes}


def evaluer_sante(cfg: ConfigSante | None = None) -> dict[str, Any]:
    t0 = time.perf_counter()
    cfg = cfg or config_par_defaut()
    etages = [
        verifier_git(cfg),
        verifier_pc(cfg),
        verifier_film_20m(cfg),
        verifier_gaia_stockage(cfg),
        verifier_web_firebase(cfg),
        verifier_gpu_pause(cfg),
    ]
    verdict = _pire(*(e['statut'] for e in etages))
    duree_ms = round((time.perf_counter() - t0) * 1000.0, 1)
    return {
        'horodatage': dt.datetime.now().isoformat(timespec='seconds'),
        'verdict': verdict,
        'duree_ms': duree_ms,
        'etages': etages,
    }


def formater_rapport(rapport: dict[str, Any]) -> str:
    lignes = [
        f"=== SANTÉ GLOBALE UNIVERS : [{rapport['verdict']}] ({rapport['duree_ms']:.0f} ms, {rapport['horodatage']}) ===",
    ]
    for i, e in enumerate(rapport['etages'], 1):
        tag = f"[{e['statut']:9s}]"
        lignes.append(f"  {i}. {tag} {e['titre']} — {e['resume']}")
        for n in e.get('notes', []):
            lignes.append(f"               -> {n}")
    return '\n'.join(lignes)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description='Tableau de bord de santé global du projet Univers (lecture seule, 0 GPU).')
    ap.add_argument('--json', action='store_true', dest='as_json', help='Sortie JSON structurée.')
    ap.add_argument('--strict', action='store_true', help='Retourne le code 1 dès un statut ATTENTION ou ALERTE.')
    args = ap.parse_args(argv)

    rapport = evaluer_sante()
    if args.as_json:
        print(json.dumps(rapport, ensure_ascii=False, indent=2))
    else:
        print(formater_rapport(rapport))

    if rapport['verdict'] == ALERTE:
        return 1
    if args.strict and rapport['verdict'] != OK:
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
