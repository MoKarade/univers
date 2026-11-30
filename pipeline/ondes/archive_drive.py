r"""Archive brute sur le Drive de Marc : copie les fichiers téléchargés par ce fil (tuiles HiPS en cache, cartes Planck,
catalogues) dans G:\My Drive\Marc\08 · Perso & projets\Projets\univers\archives\<SOURCE>\, écrit un LISEZMOI.txt,
vérifie sur G: (même nombre de fichiers, mêmes tailles), puis supprime la copie locale.
Par lots d'environ 20 Go : avant chaque lot, la file d'envoi de Drive pour ordinateur doit être vide (table operations de
sa base, lue en lecture seule) et C: doit garder au moins 150 Go libres. Avancement : donnees\pc\avancement\
ondes-archive-drive.txt (ou $UNIVERS_PC_DIR\avancement\). Usage : python archive_drive.py SOURCE=chemin_local[,...] (voir LOTS en bas)."""
import datetime, os, shutil, sqlite3, sys, time

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
D = os.environ.get('UNIVERS_ONDES_DATA', '').strip() or os.path.join(REPO, 'donnees', 'ondes')
DRIVE = r'G:\My Drive\Marc\08 · Perso & projets\Projets\univers\archives'
PC = os.environ.get('UNIVERS_PC_DIR', '').strip() or os.path.join(REPO, 'donnees', 'pc')
AV = os.path.join(PC, 'avancement', 'ondes-archive-drive.txt')
DB = os.path.expandvars(r'%LOCALAPPDATA%\Google\DriveFS\101439376997532179266\metadata_sqlite_db')
LOT = 20e9
LIBRE_MIN = 150e9

# source -> (chemins locaux, adresse d'origine, référence) ; les tuiles HiPS sont rangées en Norder<k>/Dir<d>/Npix<n>.fits
SOURCES = {
    'eROSITA-DR1-024': (['cache_hips/erosita'], 'https://erosita.mpe.mpg.de/erodat/static/hips/eRASS1_024_Rate_c010', 'Merloni et al. 2024, A&A 682, A34'),
    'AKARI-FIS-WideS-IRAP': (['cache_hips/akari90__ov-gso_P_AKARI_WideS'], 'https://cade.irap.omp.eu/documents/Ancillary/4Aladin/AKARI_WideS', 'Doi et al. 2015, PASJ 67, 50 ; carte HEALPix D. Paradis (IRAP/CADE)'),
    'AKARI-FIS-WideL-IRAP': (['cache_hips/akari140__ov-gso_P_AKARI_WideL'], 'https://cade.irap.omp.eu/documents/Ancillary/4Aladin/AKARI_WideL', 'Doi et al. 2015, PASJ 67, 50 ; carte HEALPix D. Paradis (IRAP/CADE)'),
    'Fermi-LAT-IRAP-Band3': (['cache_hips/fermi1__ov-gso_P_Fermi_Band3'], 'https://cade.irap.omp.eu/documents/Ancillary/4Aladin/Fermi_Band3', 'Atwood et al. 2009, ApJ 697, 1071 ; carte HEALPix D. Paradis (IRAP/CADE)'),
    'Fermi-LAT-IRAP-Band4': (['cache_hips/fermi2__ov-gso_P_Fermi_Band4'], 'https://cade.irap.omp.eu/documents/Ancillary/4Aladin/Fermi_Band4', 'Atwood et al. 2009, ApJ 697, 1071 ; carte HEALPix D. Paradis (IRAP/CADE)'),
    'Fermi-LAT-IRAP-Band5': (['cache_hips/fermi3__ov-gso_P_Fermi_Band5'], 'https://cade.irap.omp.eu/documents/Ancillary/4Aladin/Fermi_Band5', 'Atwood et al. 2009, ApJ 697, 1071 ; carte HEALPix D. Paradis (IRAP/CADE)'),
    'Halpha-Finkbeiner-ESA': (['cache_hips/halpha'], 'https://skies.esac.esa.int/FinkbeinerHa', 'Finkbeiner 2003, ApJS 146, 407'),
    'Haslam408-ESA': (['cache_hips_esa/haslam408'], 'https://skies.esac.esa.int/Haslam/Haslam408_dsds_Remazeilles2014_mod_HiPS', 'Haslam et al. 1982 ; Remazeilles et al. 2015'),
    'HI4PI-NHI': (['cache_hips/hi4pi'], 'https://casda.csiro.au/hips/HI4PI/P_HI4PI_NHI', 'HI4PI Collaboration 2016, A&A 594, A116'),
    'INTEGRAL-IBIS-17-35keV-IRAP': (['cache_hips/integral__ov-gso_P_INTEGRAL_17-35keV'], 'https://cade.irap.omp.eu/documents/Ancillary/4Aladin/INTEGRAL_17_35', 'Krivonos et al. 2012, A&A 545, A27 ; carte HEALPix D. Paradis (IRAP/CADE)'),
    'ROSAT-RASS-IRAP': (['cache_hips/rass__ov-gso_P_RASS'], 'https://cade.irap.omp.eu/documents/Ancillary/4Aladin/RASS', 'Voges et al. 1999, A&A 349, 389 ; carte HEALPix D. Paradis (IRAP/CADE)'),
    'AllWISE-W3': (['cache_hips/wise12'], 'https://irsa.ipac.caltech.edu/data/hips/CDS/AllWISE/W3', 'Wright et al. 2010, AJ 140, 1868 ; AllWISE (Cutri et al. 2013)'),
    'AllWISE-W4': (['cache_hips/wise22'], 'https://irsa.ipac.caltech.edu/data/hips/CDS/AllWISE/W4', 'Wright et al. 2010, AJ 140, 1868 ; AllWISE (Cutri et al. 2013)'),
    'AllWISE-W1': (['cache_hips/wise3'], 'https://irsa.ipac.caltech.edu/data/hips/CDS/AllWISE/W1', 'Wright et al. 2010, AJ 140, 1868 ; AllWISE (Cutri et al. 2013)'),
    'GALEX-GR6-FUV': (['cache_hips/galexfuv'], 'https://irsa.ipac.caltech.edu/data/hips/CDS/GALEX/GR6-03-2014/AIS-FD', 'Martin et al. 2005, ApJ 619, L1'),
    'GALEX-GR6-NUV': (['cache_hips/galexnuv'], 'https://irsa.ipac.caltech.edu/data/hips/CDS/GALEX/GR6-03-2014/AIS-ND', 'Martin et al. 2005, ApJ 619, L1'),
    'Planck-PR4': (['cache_cartes'], 'https://irsa.ipac.caltech.edu/data/Planck/release_3/all-sky-maps/maps/', 'Planck Collaboration 2020, A&A 643, A42 (PR4, NPIPE)'),
    'Fermi-4FGL': (['cache_catalogues/gll_psc_v35.fit'], 'https://fermi.gsfc.nasa.gov/ssc/data/access/lat/14yr_catalog/gll_psc_v35.fit', 'Ballet et al. 2023, arXiv:2307.12546 (4FGL-DR4)'),
    'eRASS1': (['cache_catalogues/eRASS1_Main.v1.2.fits.tar.gz'], 'https://erosita.mpe.mpg.de/dr1/AllSkySurveyData_dr1/Catalogues_dr1/MerloniA_DR1/eRASS1_Main.v1.2.fits.tar.gz', 'Merloni et al. 2024, A&A 682, A34'),
    'eRASS1-amas': (['cache_catalogues/erass1cl_primary_v3.2.fits.tgz'], 'https://erosita.mpe.mpg.de/dr1/AllSkySurveyData_dr1/Catalogues_dr1/BulbulE_DR1/erass1cl_primary_v3.2.fits.tgz', 'Bulbul et al. 2024, A&A 685, A106'),
}
# fichiers dérivés, refaits à partir de l'archive : supprimés localement avec elle, pas envoyés
DERIVES = ['cache_catalogues/eRASS1_Main.v1.2.fits', 'cache_catalogues/erass1cl_primary_v3.2.fits']


def maintenant():
    return datetime.datetime.now().strftime('%Y-%m-%dT%H:%M:%S')


DEBUT = maintenant()


def avancement(fait, total, etat, detail):
    txt = (f"nom=Archive brute sur le Drive\nfait={fait}\ntotal={total}\nunite=sources\ndebut={DEBUT}\nmaj={maintenant()}\n"
           f"etat={etat}\ndetail={detail}\n")
    os.makedirs(os.path.dirname(AV), exist_ok=True)
    with open(AV[:-4] + '.tmp', 'w', encoding='utf-8') as f:
        f.write(txt)
    os.replace(AV[:-4] + '.tmp', AV)


def file_envoi():
    """Opérations en attente dans Drive pour ordinateur (lecture seule de sa base)."""
    c = sqlite3.connect(f'file:{DB}?mode=ro', uri=True)
    try:
        return c.execute('select count(*) from operations').fetchone()[0]
    finally:
        c.close()


def libre():
    return shutil.disk_usage('C:\\').free


def fichiers(src):
    """(chemin local, chemin relatif dans l'archive) ; tuiles HiPS rangées en Norder/Dir/Npix."""
    chemin = os.path.join(D, src)
    if os.path.isfile(chemin):
        return [(chemin, os.path.basename(chemin))]
    res = []
    for d, _, fs in os.walk(chemin):
        for f in fs:
            if f.endswith('.part'):
                continue
            p = os.path.join(d, f)
            rel = os.path.relpath(p, chemin)
            parts = rel.split(os.sep)
            if len(parts) == 2 and parts[0].startswith('Norder') and parts[1].startswith('Npix'):
                n = int(parts[1][4:].split('.')[0])
                rel = os.path.join(parts[0], f'Dir{(n // 10000) * 10000}', parts[1])
            res.append((p, rel))
    return res


def attendre(detail, fait, total):
    while True:
        ops, lib = file_envoi(), libre()
        if ops == 0 and lib >= LIBRE_MIN:
            return
        if lib < LIBRE_MIN and ops == 0:
            raise SystemExit(f'C: n\'a plus que {lib / 1e9:.0f} Go libres (minimum 150) et la file d\'envoi est vide : arrêt')
        avancement(fait, total, 'en pause', f'{detail} ; attente de l\'envoi vers Google ({ops} opérations en file, C: {lib / 1e9:.0f} Go libres)')
        time.sleep(20)


def main():
    # forme « SOURCE=chemin|adresse|référence » : source ajoutée à la volée (FITS des zones fines, par exemple)
    noms = []
    # une source « =… » est prise en entier (sa référence peut contenir des virgules) ; sinon liste séparée par des virgules
    brut_args = [sys.argv[1]] if len(sys.argv) > 1 and '=' in sys.argv[1] else None
    for x in (brut_args or (sys.argv[1].split(',') if len(sys.argv) > 1 else list(SOURCES))):
        if '=' in x:
            nom, reste = x.split('=', 1)
            chemin, adresse, ref = (reste.split('|') + ['', ''])[:3]
            SOURCES[nom] = ([chemin], adresse, ref)
            x = nom
        noms.append(x)
    total, fait, dans_lot = len(noms), 0, 0.0
    for nom in noms:
        srcs, adresse, ref = SOURCES[nom]
        liste = [x for s in srcs for x in fichiers(s)]
        taille = sum(os.path.getsize(p) for p, _ in liste)
        if not liste:
            print(f'{nom} : rien en local', flush=True); fait += 1; continue
        if dans_lot + taille > LOT:
            attendre(f'avant {nom}', fait, total)
            dans_lot = 0.0
        dest = os.path.join(DRIVE, nom)
        t0 = time.time()
        for k, (p, rel) in enumerate(liste):
            cible = os.path.join(dest, rel)
            os.makedirs(os.path.dirname(cible), exist_ok=True)
            if not (os.path.exists(cible) and os.path.getsize(cible) == os.path.getsize(p)):
                shutil.copyfile(p, cible)
            if k % 100 == 0:
                avancement(fait, total, 'en cours', f'{nom} : fichier {k + 1} sur {len(liste)} ({taille / 1e9:.1f} Go)')
        with open(os.path.join(dest, 'LISEZMOI.txt'), 'w', encoding='utf-8') as f:
            f.write(f'{nom}\nAdresse d\'origine : {adresse}\nRéférence : {ref}\nTéléchargé par le fil « ciel par longueur '
                    f'd\'onde » (projet Univers), archivé le {maintenant()} (heure du Québec).\nFichiers : {len(liste)}, '
                    f'{taille} octets ({taille / 1e9:.2f} Go). Tuiles HiPS rangées en Norder<k>/Dir<d>/Npix<n>.fits, '
                    f'telles que servies (certaines compressées en gzip par le serveur).\n')
        # vérification sur G: : même nombre de fichiers, mêmes tailles, puis suppression locale
        ko = [rel for p, rel in liste if not os.path.exists(os.path.join(dest, rel)) or
              os.path.getsize(os.path.join(dest, rel)) != os.path.getsize(p)]
        if ko:
            raise SystemExit(f'{nom} : {len(ko)} fichiers différents sur G: ({ko[:5]}) ; copie locale gardée')
        for p, _ in liste:
            os.remove(p)
        for s in srcs:
            c = os.path.join(D, s)
            if os.path.isdir(c):
                shutil.rmtree(c, ignore_errors=True)
        for x in DERIVES:
            if any(x.startswith(s.rsplit('.', 1)[0][:30]) for s in srcs) and os.path.exists(os.path.join(D, x)):
                os.remove(os.path.join(D, x))
        dans_lot += taille
        fait += 1
        print(f'{nom} : {len(liste)} fichiers, {taille / 1e9:.2f} Go copiés et vérifiés sur G:, copie locale supprimée, '
              f'{time.time() - t0:.0f} s', flush=True)
        avancement(fait, total, 'en cours', f'{nom} archivé ({taille / 1e9:.1f} Go)')
    attendre('fin', fait, total)
    avancement(fait, total, 'terminé', f'{fait} sources archivées sur le Drive')
    print('TOUT_FINI', flush=True)


if __name__ == '__main__':
    main()
