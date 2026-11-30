r"""Retire des index UNIVTIL2 (rang 0) les tuiles entièrement NaN, déjà envoyées sur le Drive : les paquets gardent
leurs octets, seuls les .idx locaux changent. Usage : python nettoyer_idx.py <nom> [<nom> ...]"""
import os, struct, sys
import numpy as np

I = r'C:\tmp\natif\donnees\tuiles'
P = r'G:\My Drive\Marc\08 · Perso & projets\Projets\univers\tuiles'


def nettoyer(nom):
    for f in sorted(os.listdir(os.path.join(I, nom))):
        if not (f.startswith('ordre_') and f.endswith('.idx')):
            continue
        chemin = os.path.join(I, nom, f)
        b = open(chemin, 'rb').read()
        assert b[:8] == b'UNIVTIL2'
        k, w, n, g = struct.unpack('<IIII', b[8:24])
        idx = np.frombuffer(b[24:], dtype='<u4').copy()
        W2 = w * w * 2
        retirees = 0
        for grp in np.unique(np.nonzero(idx)[0] >> (2 * g)):
            membres = [t for t in range(grp << (2 * g), (grp + 1) << (2 * g)) if idx[t]]
            with open(os.path.join(P, nom, f'ordre_{k}', f'p{grp:06d}.bin'), 'rb') as pq:
                donnees = pq.read()
            for t in membres:
                bloc = np.frombuffer(donnees, dtype='<f2', count=w * w, offset=(int(idx[t]) - 1) * W2)
                if not np.isfinite(bloc).any():
                    idx[t] = 0
                    retirees += 1
        if retirees:
            with open(chemin + '.part', 'wb') as o:
                o.write(b[:24])
                o.write(idx.astype('<u4').tobytes())
            os.replace(chemin + '.part', chemin)
        print(f'{nom} ordre {k} : {retirees} tuiles vides retirées de l’index, {int((idx > 0).sum())} restent', flush=True)


if __name__ == '__main__':
    for nom in sys.argv[1:]:
        nettoyer(nom)
