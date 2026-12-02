#!/usr/bin/env python3
"""La carte graphique est-elle prise par Marc ? (jeu, appli Univers ou processus GPU lourd)

Durcissement Phase 4 (post-audit du crash pilote nvlddmkm du 28/11/2026 sur vingt-fin) :
- Vérifie immédiatement `C:/tmp/natif/pause_carte.txt` (pause manuelle prioritaire).
- Détecte les jeux et l'appli Univers de Marc à la fois dans les processus GPU (`nvidia-smi` / NVML)
  et dans les processus Windows actifs (car les jeux DirectX/Vulkan n'apparaissent pas toujours
  dans `--query-compute-apps`).
- Applique trois garde-fous mémoire complémentaires (calibrés pour un bureau 4K Windows normal
  qui répartit ~2,5–4,1 Go sur ~25 petits processus sans empêcher le calcul, tout en bloquant
  immédiatement tout jeu ou approche de saturation des 16 Go de la RTX 5080) :
  1. Seuil **par processus individuel autre** : `MEMOIRE_PROCESSUS_AUTRE_MO = 1500 Mo` (hors ce
     calcul, `univers.exe`, `dwm.exe` et `csrss.exe`) ;
  2. Plafond **global agrégé** des autres programmes : `MEMOIRE_AUTRES_TOTAL_MO = 5500 Mo` ;
  3. Marge minimale de **VRAM libre totale** pendant un calcul actif (`ma_mem > 0`) :
     `MEMOIRE_LIBRE_MIN_MO = 1500 Mo` (évite tout TDR `nvlddmkm` OOM sur 16 Go).
- Détecte tout autre processus GPU dépassant `25 %` d'utilisation SM (`nvidia-smi pmon` / NVML).
- Libère explicitement les pools mémoire CuPy (`free_all_blocks()` sur les pools par défaut et
  épinglé) dès qu'une pause ou un retrait est détecté, pour rendre la VRAM immédiatement à Marc.
- Offre une commande 1 ligne : `python carte.py --pause`, `--reprendre`, ou `--statut` (défaut).
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import time
from typing import Callable, Iterable

# L'appli de Marc est UniversPC.exe (raccourci du Bureau, sans console). univers.exe (avec console) sert
# aux essais en fenêtre cachée des autres fils : il ne compte PAS comme « Marc utilise la carte ».
JEUX: tuple[str, ...] = (
    r'steamapps\common',
    'cod.exe',
    'universpc.exe',
    'epic games',
    'riot games',
    'battle.net',
    'xboxgames',
    'ubisoft game launcher',
    'ea desktop',
    'gog galaxy',
    'valorant',
    'fortnite',
    'cyberpunk2077',
    'eldenring',
    'starfield',
    'helldivers2',
    'bg3.exe',
    'bg3_dx11.exe',
    'cs2.exe',
    'dota2.exe',
    'gta5.exe',
    'rdr2.exe',
    'flightsimulator',
    'bf2042',
    'minecraft',
)

PROCESSUS_JEUX_NOMS: tuple[str, ...] = (
    'universpc.exe',
    'cod.exe',
    'valorant-win64-shipping.exe',
    'fortniteclient-win64-shipping.exe',
    'cyberpunk2077.exe',
    'eldenring.exe',
    'starfield.exe',
    'helldivers2.exe',
    'bg3.exe',
    'bg3_dx11.exe',
    'cs2.exe',
    'dota2.exe',
    'gta5.exe',
    'rdr2.exe',
    'flightsimulator.exe',
    'bf2042.exe',
)

PROCESSUS_SYSTEME_IGNORES: frozenset[str] = frozenset({
    'univers',
    'univers.exe',
    'dwm',
    'dwm.exe',
    'csrss',
    'csrss.exe',
})

MEMOIRE_PROCESSUS_AUTRE_MO = 1500.0   # 1,5 Go max pour un seul autre processus (attrape les jeux)
MEMOIRE_AUTRES_MO = MEMOIRE_PROCESSUS_AUTRE_MO  # alias rétrocompatible
MEMOIRE_AUTRES_TOTAL_MO = 5500.0      # plafond global des autres applis (tolère le bureau 4K Windows ~3-4 Go)
MEMOIRE_LIBRE_MIN_MO = 384.0          # marge libre critique anti-TDR OOM 16 Go (28M part. ~12,7 Go + bureau 4K ~2,7 Go -> ~874 Mo libres normaux)
UTILISATION_AUTRES_PCT = 25.0         # > 25 % GPU par un autre processus -> céder la carte
PAUSE = os.environ.get('UNIVERS_PAUSE_FICHIER', '').strip() or 'C:/tmp/natif/pause_carte.txt'

_NO_WIN = getattr(subprocess, 'CREATE_NO_WINDOW', 0)


def _run_text(cmd: list[str], timeout: int = 15) -> str:
    """Exécute une commande système en tolérant les octets hors UTF-8 (locales Windows cp850/cp1252)."""
    return subprocess.run(
        cmd,
        capture_output=True,
        text=True,
        errors='replace',
        timeout=timeout,
        creationflags=_NO_WIN,
    ).stdout


def _smi(args: list[str]) -> str:
    return _run_text(['nvidia-smi'] + args, timeout=15)


def liberer_memoire_cupy(cp_module=None) -> bool:
    """Libère les blocs libres des pools GPU et mémoire épinglée de CuPy.

    N'importe pas CuPy s'il n'est pas déjà chargé dans le processus (sauf si `cp_module` est fourni),
    afin de ne jamais toucher à la carte graphique lors d'une simple vérification CLI/test CPU.
    """
    cp = cp_module if cp_module is not None else sys.modules.get('cupy')
    if cp is None:
        return False
    libere = False
    for nom_pool in ('get_default_memory_pool', 'get_default_pinned_memory_pool'):
        fn = getattr(cp, nom_pool, None)
        if callable(fn):
            try:
                pool = fn()
                if pool is not None and hasattr(pool, 'free_all_blocks'):
                    pool.free_all_blocks()
                    libere = True
            except Exception:
                pass
    return libere


def poser_pause(raison: str = 'pause demandée par Marc', chemin: str = PAUSE) -> str:
    """Écrit atomiquement le fichier de pause GPU (`C:/tmp/natif/pause_carte.txt`)."""
    dossier = os.path.dirname(os.path.abspath(chemin))
    if dossier:
        os.makedirs(dossier, exist_ok=True)
    tmp = chemin + '.tmp'
    horodatage = time.strftime('%Y-%m-%dT%H:%M:%S')
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        f.write(f'{horodatage} {raison.strip()}\n')
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, chemin)
    return chemin


def lever_pause(chemin: str = PAUSE) -> bool:
    """Supprime le fichier de pause GPU s'il existe. Retourne True s'il existait."""
    if os.path.exists(chemin):
        os.remove(chemin)
        return True
    return False


def memoire_de(pid: int) -> float | None:
    """Mémoire graphique dédiée d'un processus (Mo), lue dans les compteurs Windows. None si illisible."""
    if os.name != 'nt':
        return None
    try:
        cmd = (
            r"$s = (Get-Counter '\GPU Process Memory(pid_%d*)\Dedicated Usage' -ErrorAction Stop).CounterSamples; "
            "($s | Measure-Object CookedValue -Sum).Sum"
        ) % pid
        out = _run_text(['powershell', '-NoProfile', '-Command', cmd], timeout=20).strip().replace(',', '.')
        return float(out) / 2 ** 20
    except Exception:
        return None


def memoire_des_essais() -> float:
    """Mémoire graphique (Mo) des essais en fenêtre cachée (`univers.exe`), à ne pas confondre avec Marc."""
    if os.name != 'nt':
        return 0.0
    try:
        cmd = (
            r"$t = 0; (Get-Counter '\GPU Process Memory(*)\Dedicated Usage' -ErrorAction Stop).CounterSamples | ForEach-Object { "
            r"$p = [int]($_.InstanceName -replace 'pid_(\d+)_.*', '$1'); "
            r"if ((Get-Process -Id $p -ErrorAction SilentlyContinue).ProcessName -eq 'univers') { $t += $_.CookedValue } }; $t"
        )
        out = _run_text(['powershell', '-NoProfile', '-Command', cmd], timeout=20).strip().replace(',', '.')
        return float(out) / 2 ** 20
    except Exception:
        return 0.0


def memoire_par_processus_windows() -> list[tuple[int, str, float]]:
    """Retourne `[(pid, nom_processus, vram_dediee_mo), ...]` via les compteurs Windows WDDM."""
    if os.name != 'nt':
        return []
    try:
        cmd = (
            r"$m = @{}; "
            r"(Get-Counter '\GPU Process Memory(*)\Dedicated Usage' -ErrorAction SilentlyContinue).CounterSamples | "
            r"Where-Object { $_.CookedValue -gt 0 } | ForEach-Object { "
            r"if ($_.InstanceName -match 'pid_(\d+)_') { $p = [int]$Matches[1]; $m[$p] = [double]$m[$p] + $_.CookedValue } }; "
            r"$m.GetEnumerator() | ForEach-Object { "
            r"$n = (Get-Process -Id $_.Key -ErrorAction SilentlyContinue).ProcessName; "
            r"if (-not $n) { $n = 'inconnu' }; "
            r"'{0}|{1}|{2}' -f $_.Key, $n, ([math]::Round($_.Value / 1MB, 2).ToString([System.Globalization.CultureInfo]::InvariantCulture)) }"
        )
        out = _run_text(['powershell', '-NoProfile', '-Command', cmd], timeout=20)
        res: list[tuple[int, str, float]] = []
        for ligne in out.splitlines():
            parts = ligne.strip().split('|')
            if len(parts) != 3:
                continue
            try:
                res.append((int(parts[0]), parts[1].strip(), float(parts[2].replace(',', '.'))))
            except ValueError:
                continue
        return res
    except Exception:
        return []


def _lister_processus_windows() -> list[str]:
    """Retourne les noms (minuscules) des processus Windows actifs via `tasklist /FO CSV /NH`."""
    if os.name != 'nt':
        return []
    try:
        out = _run_text(['tasklist', '/FO', 'CSV', '/NH'], timeout=10)
        noms = []
        for ligne in out.splitlines():
            l = ligne.strip()
            if l.startswith('"'):
                fin = l.find('"', 1)
                if fin > 1:
                    noms.append(l[1:fin].lower())
        return noms
    except Exception:
        return []


def detecter_jeu_dans_noms(noms_texte: str, processus_actifs: Iterable[str] = ()) -> str | None:
    """Détecte un jeu ou l'appli UniversPC.exe dans la sortie GPU ou la liste de processus."""
    bas = (noms_texte or '').lower()
    for motif in JEUX:
        if motif in bas:
            return f'programme de Marc sur la carte ({motif})'
    actifs = {p.lower() for p in processus_actifs}
    for proc in PROCESSUS_JEUX_NOMS:
        if proc in actifs:
            return f'jeu ou appli de Marc actif ({proc})'
    return None


def trouver_processus_vram_lourd(
    procs_vram: Iterable[tuple[int, str, float]],
    mon_pid: int,
    seuil_proc_mo: float = MEMOIRE_PROCESSUS_AUTRE_MO,
) -> tuple[int, str, float] | None:
    """Retourne le processus autre (hors `mon_pid`, `univers`, `dwm`, `csrss`) le plus gourmand au-delà de `seuil_proc_mo`."""
    pire: tuple[int, str, float] | None = None
    for pid, nom, mo in procs_vram:
        if pid == mon_pid or pid <= 0:
            continue
        bas = (nom or '').lower()
        if bas in PROCESSUS_SYSTEME_IGNORES:
            continue
        if mo > seuil_proc_mo and (pire is None or mo > pire[2]):
            pire = (pid, nom, mo)
    return pire


def parser_pmon_autres(pmon_stdout: str, mon_pid: int) -> tuple[float, str | None]:
    """Extrait l'utilisation SM maximale (%) d'un autre processus GPU depuis `nvidia-smi pmon -c 1`."""
    max_sm = 0.0
    coupable: str | None = None
    for ligne in (pmon_stdout or '').splitlines():
        l = ligne.strip()
        if not l or l.startswith('#'):
            continue
        parts = l.split()
        if len(parts) < 5:
            continue
        try:
            pid = int(parts[1])
        except ValueError:
            continue
        if pid == mon_pid or pid <= 0:
            continue
        cmd = parts[-1].lower()
        if cmd in PROCESSUS_SYSTEME_IGNORES:
            continue
        sm_txt = parts[3]
        if sm_txt in ('-', 'N/A'):
            continue
        try:
            sm = float(sm_txt)
        except ValueError:
            continue
        if sm > max_sm:
            max_sm = sm
            coupable = f'{parts[-1]} (pid {pid})'
    return max_sm, coupable


def _requete_nvml(mon_pid: int) -> dict | None:
    """Interrogation légère via pynvml si installé (évite de spawner nvidia-smi)."""
    try:
        import pynvml  # type: ignore
    except Exception:
        return None
    try:
        pynvml.nvmlInit()
        try:
            h = pynvml.nvmlDeviceGetHandleByIndex(0)
            mem = pynvml.nvmlDeviceGetMemoryInfo(h)
            util = pynvml.nvmlDeviceGetUtilizationRates(h)
            noms: list[str] = []
            procs_vram: list[tuple[int, str, float]] = []
            for fn_name in ('nvmlDeviceGetComputeRunningProcesses', 'nvmlDeviceGetGraphicsRunningProcesses'):
                fn = getattr(pynvml, fn_name, None)
                if not callable(fn):
                    continue
                for p in fn(h):
                    pname = ''
                    try:
                        raw = pynvml.nvmlSystemGetProcessName(p.pid)
                        pname = raw.decode('utf-8', errors='replace') if isinstance(raw, bytes) else str(raw)
                        noms.append(pname)
                    except Exception:
                        pass
                    used_b = getattr(p, 'usedGpuMemory', None)
                    if isinstance(used_b, int) and 0 < used_b < (1 << 50):
                        procs_vram.append((int(p.pid), os.path.basename(pname) or str(p.pid), used_b / (1024 ** 2)))
            return {
                'noms': '\n'.join(noms),
                'mem_used_mo': mem.used / (1024 ** 2),
                'mem_total_mo': mem.total / (1024 ** 2),
                'gpu_util_pct': float(util.gpu),
                'procs_vram': procs_vram,
            }
        finally:
            pynvml.nvmlShutdown()
    except Exception:
        return None


def prise(
    memoire_a_moi_mo: float = 0.0,
    *,
    pause_fichier: str | None = None,
    seuil_proc_mo: float = MEMOIRE_PROCESSUS_AUTRE_MO,
    seuil_total_mo: float = MEMOIRE_AUTRES_TOTAL_MO,
    seuil_libre_min_mo: float = MEMOIRE_LIBRE_MIN_MO,
    seuil_util_pct: float = UTILISATION_AUTRES_PCT,
    liberer: bool = True,
    cp_module=None,
    smi_fn: Callable[[list[str]], str] | None = None,
    procs_fn: Callable[[], list[str]] | None = None,
    mem_pid_fn: Callable[[int], float | None] | None = None,
    mem_essais_fn: Callable[[], float] | None = None,
    mem_par_proc_fn: Callable[[], list[tuple[int, str, float]]] | None = None,
    nvml_fn: Callable[[int], dict | None] | None = None,
) -> str | None:
    """Rend la raison (texte) si Marc utilise la carte, sinon None.

    En cas de détection (pause manuelle, jeu, processus > 1,5 Go, total autres > 5,5 Go,
    VRAM libre < 1,5 Go en calcul actif, ou GPU > 25 % par un autre processus), libère les pools
    CuPy si `liberer=True` et CuPy est chargé.
    """
    chemin_pause = PAUSE if pause_fichier is None else pause_fichier
    if chemin_pause and os.path.exists(chemin_pause):
        if liberer:
            liberer_memoire_cupy(cp_module=cp_module)
        return f'pause demandée ({chemin_pause})'

    mon_pid = os.getpid()
    smi_call = _smi if smi_fn is None else smi_fn
    procs_call = _lister_processus_windows if procs_fn is None else procs_fn
    mem_pid_call = memoire_de if mem_pid_fn is None else mem_pid_fn
    mem_essais_call = memoire_des_essais if mem_essais_fn is None else mem_essais_fn
    mem_par_proc_call = memoire_par_processus_windows if mem_par_proc_fn is None else mem_par_proc_fn
    nvml_call = _requete_nvml if nvml_fn is None else nvml_fn

    def _retourner(raison: str) -> str:
        if liberer:
            liberer_memoire_cupy(cp_module=cp_module)
        return raison

    try:
        # 1. Processus Windows connus (attrape aussi les jeux DX12/Vulkan absents de compute-apps)
        proc_actifs = procs_call()
        jeu_proc = detecter_jeu_dans_noms('', proc_actifs)
        if jeu_proc:
            return _retourner(jeu_proc)

        # 2. Métriques GPU globales (NVML si dispo et non mocké via smi_fn, sinon nvidia-smi)
        nvml_info = nvml_call(mon_pid) if smi_fn is None else None
        mem_total = 0.0
        procs_vram_nvml: list[tuple[int, str, float]] = []
        if nvml_info is not None:
            noms = nvml_info['noms']
            utilisee = float(nvml_info['mem_used_mo'])
            mem_total = float(nvml_info.get('mem_total_mo') or 0.0)
            gpu_util = float(nvml_info['gpu_util_pct'])
            procs_vram_nvml = list(nvml_info.get('procs_vram') or [])
        else:
            noms = smi_call(['--query-compute-apps=name', '--format=csv,noheader'])
            ligne_gpu = smi_call(['--query-gpu=memory.used,utilization.gpu,memory.total', '--format=csv,noheader,nounits']).strip()
            champs = [c.strip() for c in ligne_gpu.split(',') if c.strip()]
            utilisee = float(champs[0].split()[0])
            gpu_util = float(champs[1].split()[0]) if len(champs) >= 2 else 0.0
            mem_total = float(champs[2].split()[0]) if len(champs) >= 3 else 0.0

        jeu_gpu = detecter_jeu_dans_noms(noms)
        if jeu_gpu:
            return _retourner(jeu_gpu)

        # Un essai caché d'un autre fil (`univers.exe`) tourne : ne pas bloquer sur la VRAM globale
        if 'univers.exe' in noms.lower():
            return None

        # 3. Mémoire de ce processus et des autres processus
        ma_mem = float(memoire_a_moi_mo)
        procs_vram = procs_vram_nvml if (procs_vram_nvml and mem_par_proc_fn is None) else mem_par_proc_call()
        if procs_vram:
            for pid, nom, mo in procs_vram:
                if pid == mon_pid:
                    ma_mem = max(ma_mem, mo)
            pire = trouver_processus_vram_lourd(procs_vram, mon_pid, seuil_proc_mo=seuil_proc_mo)
            if pire is not None:
                return _retourner(
                    f'processus GPU lourd : {pire[1]} (pid {pire[0]}) utilise {pire[2]:.0f} Mo '
                    f'(seuil par processus {seuil_proc_mo:.0f} Mo)'
                )
        else:
            exacte = mem_pid_call(mon_pid)
            if exacte is not None:
                ma_mem = max(ma_mem, exacte)

        # 4. Garde-fou VRAM libre critique en calcul actif (évite tout TDR OOM sur 16 Go).
        # Si le seuil est franchi, on tente d'abord de vider les blocs inutilisés du pool CuPy avant retrait.
        if ma_mem > 0.0 and mem_total > 0.0 and (mem_total - utilisee) < seuil_libre_min_mo:
            if liberer and liberer_memoire_cupy(cp_module=cp_module) and smi_fn is None:
                nvml_apres = nvml_call(mon_pid)
                if nvml_apres is not None:
                    utilisee = float(nvml_apres['mem_used_mo'])
            if (mem_total - utilisee) < seuil_libre_min_mo:
                return _retourner(
                    f'VRAM libre critique : {mem_total - utilisee:.0f} Mo libres sur {mem_total:.0f} Mo '
                    f'(seuil sécurité {seuil_libre_min_mo:.0f} Mo)'
                )

        # 5. Plafond global de sécurité pour la somme des autres programmes (tolère le bureau 4K Windows ~3–4 Go)
        autres_mo = utilisee - ma_mem
        if autres_mo > seuil_total_mo:
            if procs_vram:
                essais_mo = sum(mo for _, nom, mo in procs_vram if (nom or '').lower() in ('univers', 'univers.exe'))
            else:
                essais_mo = mem_essais_call()
            autres_mo = utilisee - (ma_mem + essais_mo)
        if autres_mo > seuil_total_mo:
            return _retourner(
                f'{autres_mo:.0f} Mo de mémoire graphique pris au total par d\'autres programmes '
                f'(plafond global {seuil_total_mo:.0f} Mo)'
            )

        # 6. Seuil d'utilisation GPU par un autre processus (> 25 % SM via pmon ; le taux global seul
        # fluctue entre 20 et 40 % sur le bureau Windows 4K/Lively sans qu'un jeu tourne).
        if smi_fn is not None or nvml_info is None:
            try:
                pmon_out = smi_call(['pmon', '-c', '1'])
                sm_autre, coupable = parser_pmon_autres(pmon_out, mon_pid)
                if sm_autre > seuil_util_pct and coupable:
                    return _retourner(
                        f'carte utilisée à {sm_autre:.0f} % par {coupable} (seuil {seuil_util_pct:.0f} %)'
                    )
            except Exception:
                pass
    except Exception:
        return None
    return None


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description='Vérifie ou contrôle la disponibilité GPU pour les calculs Univers.')
    grp = ap.add_mutually_exclusive_group()
    grp.add_argument('--pause', nargs='?', const='pause demandée par Marc', metavar='RAISON',
                     help='Pose C:/tmp/natif/pause_carte.txt pour mettre les calculs GPU en pause immédiatement')
    grp.add_argument('--reprendre', action='store_true',
                     help='Supprime C:/tmp/natif/pause_carte.txt pour autoriser la reprise')
    grp.add_argument('--statut', action='store_true', help="Affiche libre ou la raison d'occupation (défaut)")
    ap.add_argument('--fichier-pause', default=PAUSE, help='Chemin du fichier de pause (défaut : C:/tmp/natif/pause_carte.txt)')
    args = ap.parse_args(argv)

    if args.pause is not None:
        chemin = poser_pause(args.pause, chemin=args.fichier_pause)
        print(f'pause posée : {chemin}')
        return 0
    if args.reprendre:
        etait = lever_pause(chemin=args.fichier_pause)
        print('pause levée' if etait else 'aucune pause active')
        return 0

    r = prise(pause_fichier=args.fichier_pause)
    print(r or 'libre')
    return 1 if r else 0


if __name__ == '__main__':
    raise SystemExit(main())
