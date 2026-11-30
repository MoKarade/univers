r"""Publie l'état des cartes du ciel pour l'appli (donnees\pc\avancement\cartes_du_ciel.txt ou $UNIVERS_PC_DIR), toutes les 15 s.
État lu dans logs/ : un relevé est fini quand son journal contient « Écrit » ou une erreur finale.
Fichier logs/_etape.txt (facultatif) : étape en cours après les téléchargements ; logs/_fin.txt : arrêt."""
import os, time, glob, datetime
REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
D = os.environ.get('UNIVERS_ONDES_DATA', '').strip() or os.path.join(REPO, 'donnees', 'ondes')
PC = os.environ.get('UNIVERS_PC_DIR', '').strip() or os.path.join(REPO, 'donnees', 'pc')
SORTIE = os.path.join(PC, 'avancement', 'cartes_du_ciel.txt')
NOMS = 'hi4pi haslam408 planck30 planck70 planck143 planck353 planck857 rass erosita fermi1 fermi2 fermi3 integral akari90 akari140 halpha galexfuv galexnuv wise12 wise22 wise3 2massk planck44 planck100 planck217 planck545'.split()
LIB = dict(hi4pi='Radio 21 cm', haslam408='Radio 408 MHz', rass='Rayons X ROSAT', erosita='Rayons X eROSITA',
           integral='Rayons X durs INTEGRAL', halpha='Raie Hα', akari90='Infrarouge 90 µm', akari140='Infrarouge 140 µm',
           fermi1='Gamma 0,3-1 GeV', fermi2='Gamma 1-3 GeV', fermi3='Gamma 3-300 GeV')
DEBUT = '2026-11-12T14:50:00'

def lire(n):
    try:
        return open(os.path.join(D, 'logs', n + '.log'), encoding='utf-8', errors='replace').read().splitlines()
    except OSError:
        return None

def etat():
    fait, reussis, encours = 0, 0, None
    for n in NOMS:
        l = lire(n)
        if l is None:
            continue
        if any(x.startswith('Écrit') for x in l):
            fait += 1; reussis += 1
        elif l and ('aucun' in l[-1] or 'Error' in l[-1] or 'absentes' in l[-1]):
            fait += 1
        else:
            prog = [x for x in l if 'tuiles,' in x]
            encours = f"Téléchargement : {LIB.get(n, n)} ({prog[-1].strip().split(' tuiles')[0].replace('/', ' tuiles sur ')})" if prog else f"Téléchargement : {LIB.get(n, n)}"
    return fait, reussis, encours

def ecrire(etat_txt, fait, detail):
    maj = datetime.datetime.now().strftime('%Y-%m-%dT%H:%M:%S')
    txt = (f"nom=Cartes du ciel par longueur d'onde\nfait={fait}\ntotal={len(NOMS)}\nunite=cartes\ndebut={DEBUT}\n"
           f"maj={maj}\netat={etat_txt}\ndetail={detail}\n")
    os.makedirs(os.path.dirname(SORTIE), exist_ok=True)
    with open(SORTIE[:-4] + '.tmp', 'w', encoding='utf-8') as f:
        f.write(txt)
    os.replace(SORTIE[:-4] + '.tmp', SORTIE)

def main():
    while True:
        fait, reussis, encours = etat()
        fin = os.path.join(D, 'logs', '_fin.txt')
        if os.path.exists(fin):
            ecrire('terminé' if reussis else 'échec', fait, f'{reussis} cartes réussies sur {len(NOMS)} (les autres : serveur du CDS en panne)')
            break
        try:
            etape = open(os.path.join(D, 'logs', '_etape.txt'), encoding='utf-8').read().strip()
        except OSError:
            etape = ''
        ecrire('en cours', fait, encours or etape or f'{reussis} cartes réussies, relevés en reprise sur d\'autres serveurs')
        time.sleep(15)


if __name__ == '__main__':
    main()
