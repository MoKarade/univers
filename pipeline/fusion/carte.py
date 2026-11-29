#!/usr/bin/env python3
"""La carte graphique est-elle prise par Marc ? (jeu, ou son appli Univers)

28/11/2026 : un jeu ne compte que s'il est vivant ET a une fenêtre ou travaille sur la carte (un jeu resté ouvert en
arrière-plan, sans fenêtre ni travail 3D, ne bloque plus le calcul). L'appli Univers (UniversPC.exe, et univers.exe des
essais) est rendue à part par appli_ouverte() : le grand calcul (rencontre.py) continue alors en retrait au lieu de s'arrêter.
Les appels sans appli=False (tirs de réglage) gardent l'ancienne règle : l'appli de Marc les met en pause.

Le taux d'occupation ne suffit pas : le bureau seul (vidéo, outils) fait varier la carte entre 20 et 40 % sans que Marc
joue (mesuré le 19/11/2026 : l'essai du groupe a attendu deux heures pour rien). On regarde donc QUI utilise la carte :
un programme d'un dossier de jeux (steamapps), Call of Duty, ou l'appli Univers ; et, en secours, une mémoire graphique
prise par les autres programmes au-delà de MEMOIRE_AUTRES_MO.
"""
import os
import subprocess

# L'appli de Marc est UniversPC.exe (raccourci du Bureau, sans console). univers.exe (avec console) sert aux essais en fenêtre
# cachée des autres fils : il ne compte PAS comme « Marc utilise la carte », sinon ces essais affament le calcul (constaté le
# 20/11 : six tirs d'orbites refusés d'affilée).
JEUX = (r'steamapps\common', 'cod.exe', 'epic games', 'riot games', 'battle.net')
APPLI_MARC = 'universpc.exe'
APPLIS = (APPLI_MARC, 'univers.exe')      # retrait du grand calcul pour l'une comme pour l'autre
SEUIL_3D = 5.0      # % d'utilisation 3D d'un programme de jeu sans fenêtre au-delà duquel il compte comme un jeu
MEMOIRE_AUTRES_MO = 7000
PAUSE = 'C:/tmp/natif/pause_carte.txt'


def _smi(args):
    return subprocess.run(['nvidia-smi'] + args, capture_output=True, text=True, timeout=20,
                          creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0)).stdout


def _ps(cmd, timeout=30):
    return subprocess.run(['powershell', '-NoProfile', '-Command', cmd], capture_output=True, text=True, timeout=timeout,
                          creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0)).stdout.strip()


def jeu_actif(pid):
    """Le programme pid est-il un jeu en train de servir ? Vivant, et fenêtre visible ou travail 3D au-delà de SEUIL_3D.
    En cas de doute (lecture impossible), on répond oui : rendre la carte à tort coûte moins que gêner Marc."""
    try:
        cmd = ("$p = Get-Process -Id %d -ErrorAction SilentlyContinue; if (-not $p) { 'mort'; exit }; "
               "if ($p.MainWindowHandle -ne 0) { 'fenetre'; exit }; "
               r"$s = (Get-Counter '\GPU Engine(pid_%d_*engtype_3D)\Utilization Percentage' -ErrorAction SilentlyContinue).CounterSamples; "
               "'{0}' -f ($s | Measure-Object CookedValue -Sum).Sum") % (pid, pid)
        out = _ps(cmd)
        if out == 'mort': return False
        if out == 'fenetre' or not out: return True
        return float(out.replace(',', '.') or 0) > SEUIL_3D
    except Exception:
        return True


# Guet rapide (29/11/2026) : le contrôle de prise() ne passe qu'entre deux pas du calcul, au plus toutes les 30 s. Le 28/11 à
# 19 h 48, The Quarry a démarré pendant un pas ; le film tenait 15 Go, il ne s'est pas retiré à temps et Marc a dû l'arrêter.
# jeu_lance() lit la liste des programmes (pas nvidia-smi : un jeu y apparaît seulement quand il a déjà pris la carte) et voit
# un jeu dès son lancement. Ne comptent que les programmes lancés après le début du calcul, ou qui ont une fenêtre : un
# programme de jeu resté ouvert en arrière-plan avant le départ ne fait pas se retirer le calcul en boucle.
GUET = r'steamapps\\common|\\cod\.exe$'


def jeu_lance(depuis):
    """Raison (texte) si un jeu vient d'être lancé (après l'heure `depuis`, en secondes epoch) ou a une fenêtre, ou si la
    pause est demandée ; sinon None. Environ 0,5 s : à appeler depuis un fil d'exécution à part (rencontre.Calcul)."""
    if os.path.exists(PAUSE): return 'pause demandée (' + PAUSE + ')'
    try:
        cmd = ("Get-Process | Where-Object { $_.Path -and $_.Path -match '%s' } | ForEach-Object { "
               "'{0}|{1}|{2}|{3}' -f $_.Id, $_.MainWindowHandle, ([DateTimeOffset]$_.StartTime).ToUnixTimeSeconds(), $_.Path }") % GUET
        for ligne in _ps(cmd, timeout=20).splitlines():
            pid, fen, debut, chemin = (ligne.split('|', 3) + ['', '', ''])[:4]
            if fen.strip() not in ('', '0') or float(debut or 0) >= depuis:
                return f'jeu lancé ({os.path.basename(chemin.strip())})'
    except Exception:
        return None
    return None


def appli_ouverte():
    """Nom de l'appli Univers ouverte (UniversPC.exe ou univers.exe), sinon None. Lue dans la liste des programmes, pas
    dans nvidia-smi : une appli Vulkan n'y apparaît pas toujours."""
    try:
        out = subprocess.run(['tasklist', '/FO', 'CSV', '/NH'], capture_output=True, text=True, timeout=20,
                             creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0)).stdout.lower()
        for a in APPLIS:
            if f'"{a}"' in out: return a
    except Exception:
        pass
    return None


def memoire_de(pid):
    """Mémoire graphique dédiée d'un processus (Mo), lue dans les compteurs de Windows. None si la lecture échoue.
    nvidia-smi ne donne pas ce chiffre par programme sous Windows, et la réserve de CuPy sous-estime la part du calcul
    (constaté le 20/11 : un tir de réglage se mettait en pause à cause de sa propre mémoire)."""
    try:
        cmd = (r"$s = (Get-Counter '\GPU Process Memory(pid_%d*)\Dedicated Usage' -ErrorAction Stop).CounterSamples; "
               "($s | Measure-Object CookedValue -Sum).Sum") % pid
        out = subprocess.run(['powershell', '-NoProfile', '-Command', cmd], capture_output=True, text=True, timeout=30,
                             creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0)).stdout.strip().replace(',', '.')
        return float(out) / 2 ** 20
    except Exception:
        return None


def memoire_des_essais():
    """Mémoire graphique (Mo) des essais en fenêtre cachée des autres fils (univers.exe) : ce n'est pas Marc, elle ne doit
    pas mettre le calcul en pause (constaté le 20/11 : un essai de 10 Go bloquait les tirs d'orbites). 0 si illisible."""
    try:
        cmd = (r"$t = 0; (Get-Counter '\GPU Process Memory(*)\Dedicated Usage' -ErrorAction Stop).CounterSamples | ForEach-Object { "
               r"$p = [int]($_.InstanceName -replace 'pid_(\d+)_.*', '$1'); "
               r"if ((Get-Process -Id $p -ErrorAction SilentlyContinue).ProcessName -eq 'univers') { $t += $_.CookedValue } }; $t")
        out = subprocess.run(['powershell', '-NoProfile', '-Command', cmd], capture_output=True, text=True, timeout=30,
                             creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0)).stdout.strip().replace(',', '.')
        return float(out) / 2 ** 20
    except Exception:
        return 0.0


def prise(memoire_a_moi_mo=0.0, appli=True):
    """Rend la raison (texte) si Marc utilise la carte, sinon None. memoire_a_moi_mo : mémoire graphique de ce calcul.
    appli=False : l'appli Univers n'est pas comptée (l'appelant passe en retrait avec appli_ouverte())."""
    if os.path.exists(PAUSE): return 'pause demandée (' + PAUSE + ')'      # créneau cédé à un autre fil : supprimer le fichier pour reprendre
    try:
        lignes = _smi(['--query-compute-apps=pid,name', '--format=csv,noheader']).lower().splitlines()
        noms = ' '.join(lignes)
        if appli and APPLI_MARC in noms: return f'programme de Marc sur la carte ({APPLI_MARC})'
        for ligne in lignes:
            pid, _, nom = ligne.partition(',')
            for j in JEUX:
                if j in nom and jeu_actif(int(pid.strip() or 0)): return f'programme de Marc sur la carte ({j})'
        # Un essai caché d'un autre fil (univers.exe, jusqu'à 10 Go) est sur la carte : la règle de mémoire ne dit plus rien de
        # Marc, on ne l'applique pas (20/11 : sept retraits d'affilée, le compteur Windows par programme répondait trop tard).
        if 'univers.exe' in noms or (not appli and APPLI_MARC in noms): return None
        utilisee = float(_smi(['--query-gpu=memory.used', '--format=csv,noheader,nounits']).split()[0])
        exacte = memoire_de(os.getpid())
        if exacte is not None: memoire_a_moi_mo = max(memoire_a_moi_mo, exacte)
        if utilisee - memoire_a_moi_mo > MEMOIRE_AUTRES_MO: memoire_a_moi_mo += memoire_des_essais()
        if utilisee - memoire_a_moi_mo > MEMOIRE_AUTRES_MO: return f'{utilisee - memoire_a_moi_mo:.0f} Mo de mémoire graphique pris par d\'autres programmes'
    except Exception:
        return None
    return None


if __name__ == '__main__':
    import sys
    r = prise(appli='--sans-appli' not in sys.argv)      # --sans-appli : le veilleur du grand calcul, qui tourne en retrait
    print(r or 'libre')
    raise SystemExit(1 if r else 0)
