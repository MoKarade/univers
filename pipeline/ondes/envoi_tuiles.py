r"""Envoie les paquets de tuiles d'un relevé (tuiles_paquets\<nom>\ordre_K\p######.bin) sur le Drive de Marc, dans
G:\My Drive\Marc\08 · Perso & projets\Projets\univers\tuiles\<nom>\ordre_K\, vérifie (même nombre de fichiers, mêmes
tailles), puis supprime la copie locale. Par lots d'environ 20 Go : avant chaque lot, la file d'envoi de Drive pour
ordinateur doit être vide (table operations de sa base, lue en lecture seule) et C: doit garder au moins 150 Go libres.
Usage : python envoi_tuiles.py <nom> [<nom> ...]"""
import os, shutil, sqlite3, sys, time

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
D = os.path.join(os.environ.get('UNIVERS_ONDES_DATA', '').strip() or os.path.join(REPO, 'donnees', 'ondes'), 'tuiles_paquets')
DRIVE = r'G:\My Drive\Marc\08 · Perso & projets\Projets\univers\tuiles'
DB = os.path.expandvars(r'%LOCALAPPDATA%\Google\DriveFS\101439376997532179266\metadata_sqlite_db')
LOT = 20e9
LIBRE_MIN = 150e9


def file_envoi():
    c = sqlite3.connect(f'file:{DB}?mode=ro', uri=True)
    try:
        return c.execute('select count(*) from operations').fetchone()[0]
    finally:
        c.close()


def attendre():
    while True:
        ops, lib = file_envoi(), shutil.disk_usage('C:\\').free
        if ops == 0 and lib >= LIBRE_MIN:
            return
        if ops == 0:
            raise SystemExit(f'C: n\'a plus que {lib / 1e9:.0f} Go libres (minimum 150) : arrêt')
        print(f'  attente de l\'envoi vers Google : {ops} opérations, C: {lib / 1e9:.0f} Go libres', flush=True)
        time.sleep(30)


def envoyer(nom):
    base = os.path.join(D, nom)
    liste = []
    for d, _, fs in os.walk(base):
        for f in fs:
            if f.startswith('p') and f.endswith('.bin'):
                p = os.path.join(d, f)
                liste.append((p, os.path.relpath(p, base), os.path.getsize(p)))
    if not liste:
        print(f'{nom} : aucun paquet local', flush=True)
        return
    total = sum(t for _, _, t in liste)
    attendre()
    dans_lot, t0 = 0.0, time.time()
    for k, (p, rel, t) in enumerate(liste):
        if dans_lot + t > LOT:
            attendre()
            dans_lot = 0.0
        cible = os.path.join(DRIVE, nom, rel)
        os.makedirs(os.path.dirname(cible), exist_ok=True)
        if not (os.path.exists(cible) and os.path.getsize(cible) == t):
            shutil.copyfile(p, cible)
        dans_lot += t
    ko = [rel for p, rel, t in liste if not os.path.exists(os.path.join(DRIVE, nom, rel))
          or os.path.getsize(os.path.join(DRIVE, nom, rel)) != t]
    if ko:
        raise SystemExit(f'{nom} : {len(ko)} paquets différents sur G: ({ko[:5]}) ; copie locale gardée')
    for p, _, _ in liste:
        os.remove(p)
    print(f'{nom} : {len(liste)} paquets, {total / 1e9:.2f} Go copiés et vérifiés sur G:, copie locale supprimée, '
          f'{time.time() - t0:.0f} s', flush=True)


if __name__ == '__main__':
    # un seul envoi à la fois (envoi de fin de relevé et envoi intermédiaire) : verrou par fichier exclusif
    os.makedirs(D, exist_ok=True)
    verrou = os.path.join(D, '.envoi.lock')
    while True:
        try:
            fd = os.open(verrou, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
            break
        except FileExistsError:
            if time.time() - os.path.getmtime(verrou) > 6 * 3600:      # verrou abandonné (processus tué)
                os.remove(verrou)
                continue
            time.sleep(15)
    try:
        for nom in sys.argv[1:]:
            envoyer(nom)
    finally:
        os.close(fd)
        os.remove(verrou)
