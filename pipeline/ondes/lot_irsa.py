r"""Lance les 15 relevés restants (au plus 3 à la fois, au plus 2 Planck) et publie l'avancement pour l'appli
(donnees\pc\avancement\cartes_du_ciel.txt ou $UNIVERS_PC_DIR) toutes les 15 s. Écrit logs\<nom>.log et logs\_lot.txt."""
import os, subprocess, time, datetime
REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
D = os.environ.get('UNIVERS_ONDES_DATA', '').strip() or os.path.join(REPO, 'donnees', 'ondes')
SCRIPT = os.path.join(REPO, 'pipeline', 'natif', 'ciel_bandes.py')
PC = os.environ.get('UNIVERS_PC_DIR', '').strip() or os.path.join(REPO, 'donnees', 'pc')
SORTIE = os.path.join(PC, 'avancement', 'cartes_du_ciel.txt')
import sys
# usage : lot_irsa.py [noms séparés par des virgules] [arguments passés à ciel_bandes.py...]
NOMS = sys.argv[1].split(',') if len(sys.argv) > 1 else 'planck857 planck545 planck353 planck143 planck70 planck30 planck217 planck100 planck44 wise12 wise22 wise3 galexfuv galexnuv 2massk'.split()
EXTRA = sys.argv[2:]
LIB = {n: ('Planck ' + n[6:] + ' GHz') for n in NOMS if n.startswith('planck')}
LIB.update({'wise12': 'WISE 12 µm', 'wise22': 'WISE 22 µm', 'wise3': 'WISE 3,4 µm', 'galexfuv': 'GALEX UV lointain',
            'galexnuv': 'GALEX UV proche', '2massk': '2MASS K', 'akari90': 'AKARI 90 µm', 'akari140': 'AKARI 140 µm',
            'rass': 'ROSAT', 'erosita': 'eROSITA'})
DEBUT = datetime.datetime.now().strftime('%Y-%m-%dT%H:%M:%S')
MAX, MAXP = 3, 2

def ecrire(etat, fait, detail):
    txt = (f"nom=Cartes du ciel par longueur d'onde\nfait={fait}\ntotal={len(NOMS)}\nunite=cartes\ndebut={DEBUT}\n"
           f"maj={datetime.datetime.now().strftime('%Y-%m-%dT%H:%M:%S')}\netat={etat}\ndetail={detail}\n")
    os.makedirs(os.path.dirname(SORTIE), exist_ok=True)
    with open(SORTIE[:-4] + '.tmp', 'w', encoding='utf-8') as f:
        f.write(txt)
    os.replace(SORTIE[:-4] + '.tmp', SORTIE)

def progres(n):
    lib = LIB.get(n, n)
    try:
        l = open(os.path.join(D, 'logs', n + '.log'), encoding='utf-8', errors='replace').read().splitlines()
    except OSError:
        return lib
    for x in reversed(l):
        x = x.strip()
        if x.endswith(' Mo') and '/' in x:
            return f"{lib} ({x.replace(' / ', ' sur ')})"
        if 'tuiles,' in x:
            a = x.split(' tuiles')[0].split('/')
            return f"{lib} (tuile {a[0]} sur {a[1]})"
    return lib

def main():
    local_app_data = os.environ.get('LOCALAPPDATA', '').strip()
    if not local_app_data:
        raise SystemExit("LOCALAPPDATA non défini (requis pour localiser univers-gpu-venv)")
    py = os.path.join(local_app_data, r'univers-gpu-venv\Scripts\python.exe')
    attente, actifs, fini, reussis = list(NOMS), {}, [], []
    os.makedirs(os.path.join(D, 'logs'), exist_ok=True)
    journal = open(os.path.join(D, 'logs', '_lot.txt'), 'a', encoding='utf-8')
    dernier = 0
    try:
        while attente or actifs:
            for n, p in list(actifs.items()):
                if p.poll() is not None:
                    del actifs[n]; fini.append(n)
                    if p.returncode == 0: reussis.append(n)
                    journal.write(f'FIN {n} code={p.returncode}\n'); journal.flush()
            while attente and len(actifs) < MAX:
                nb_p = sum(k.startswith('planck') for k in actifs)
                n = next((k for k in attente if not (k.startswith('planck') and nb_p >= MAXP)), None)
                if n is None: break
                attente.remove(n)
                actifs[n] = subprocess.Popen([py, '-u', SCRIPT, D, n] + EXTRA, stdout=open(os.path.join(D, 'logs', n + '.log'), 'w', encoding='utf-8'),
                                             stderr=subprocess.STDOUT, env=dict(os.environ, PYTHONIOENCODING='utf-8'),
                                             creationflags=0x08000000)  # CREATE_NO_WINDOW
            if time.time() - dernier > 15:
                ecrire('en cours', len(fini), 'Téléchargement : ' + ' ; '.join(progres(n) for n in actifs) if actifs else 'Fin des téléchargements')
                dernier = time.time()
            time.sleep(2)
        ecrire('en cours', len(fini), f'{len(reussis)} cartes téléchargées sur {len(NOMS)} ; contrôle des images')
        journal.write('TOUT_FINI\n')
    finally:
        journal.close()


if __name__ == '__main__':
    main()
