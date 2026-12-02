#!/usr/bin/env python3
"""TOUS les astéroïdes et les comètes connus du JPL -> asteroides.bin et asteroides_noms.txt pour l'appli PC.

Remplace le sous-ensemble de la page (123 530 astéroïdes, sans les numéros 1 à 718 : ni Cérès, ni Vesta) par la base
complète du JPL : Small-Body Database, https://ssd-api.jpl.nasa.gov/sbdb_query.api (pleine précision), astéroïdes
(sb-kind=a) puis comètes (sb-kind=c).
Pour chaque corps : demi-grand axe a (UA), excentricité e, inclinaison i, nœud om, argument du périhélie w,
anomalie moyenne ma (degrés), date de ces éléments (jour julien), magnitude absolue H (astéroïdes) ou magnitude totale
M1 (comètes ; repli documenté : 99,0 = magnitude non mesurée, jamais inventée).
Orbites gérées sans changer le format « UNIVAST1 » (10 colonnes float32 : Px, Py, Pz, Qx, Qy, Qz, e, M0, n, H) :
- elliptiques (0 <= e < 1, a > 0) : P = a p̂, Q = a√(1-e²) q̂, n = k_G / a^(3/2), M0 ramené modulo 2π ;
- paraboliques / quasi-paraboliques (1 <= e < 1,0005, q > 0, tp connu) : codées e = 1,0 (Barker : P = q p̂, Q = 2q q̂,
  n = k_G / √(2 q³), M0 = n (epoch - tp)), ce qui évite la perte de précision float32 sur (e - 1) ;
- hyperboliques (e >= 1,0005, dont les objets interstellaires confirmés 1I/'Oumuamua, 2I/Borisov, 3I/ATLAS) :
  P = |a| p̂, Q = |a|√(e²-1) q̂, n = k_G / |a|^(3/2), M0 = n (epoch - tp) (non ramené modulo 2π).
Les comètes disparues ou détruites (préfixe « D ») sont écartées.

Noms : « Nom~désignation », un par ligne ; les comètes et objets interstellaires sont rangés à la fin avec « ~c »
(« Halley~1P~c », « 'Oumuamua~1I~c », « Borisov~2I~c », « ATLAS~3I~c »).
Avec --controle : astéroïdes comparés à JPL Horizons (ref_asteroides.json, 154 jours après) et à Cérès, Pallas, Vesta,
Hygie de app/test/nbody_ref.json ; comètes comparées à ref_cometes.json ; écart exigé sous 0,002 UA.
Comètes périodiques : l'orbite de la base date parfois de dizaines d'années (écart mesuré jusqu'à 0,67 UA) ; on prend
donc l'orbite à jour lue dans Horizons par cometes_horizons.py quand elle existe.
Usage : python asteroides_jpl.py <dossier de sortie> [--controle]
"""
import json
import math
import os
import sys
import urllib.request

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from etoiles import ROOT, ALIGN      # noqa: E402
from asteroides import MAGIC, K_GAUSS, position      # noqa: E402

BASE = 'https://ssd-api.jpl.nasa.gov/sbdb_query.api?full-prec=true&fields='
URL_AST = BASE + 'pdes,name,a,e,i,om,w,ma,epoch,H,q,tp&sb-kind=a'
URL_COM = BASE + 'pdes,name,a,e,i,om,w,ma,epoch,M1,q,tp,prefix&sb-kind=c'

# Repli documenté quand H (astéroïde) ou M1 (comète) manque dans le JPL SBDB : 99,0 signifie « magnitude inconnue »
# (l'astéroïde ou la comète reste invisible en lumière réelle pure : aucune magnitude n'est inventée).
MAG_INCONNUE = 99.0
# En deçà de 1,0005, (e - 1) perd trop de bits en float32 : on encode en parabole exacte (Barker, e = 1,0).
SEUIL_PARABOLIQUE = 1.0005
# Objets interstellaires confirmés : désignation provisoire SBDB -> (nom UAI, code UAI).
INTERSTELLAIRES = {
    '2017 U1': ("'Oumuamua", '1I'),
    '2019 Q4': ('Borisov', '2I'),
    '2025 N1': ('ATLAS', '3I'),
}


def lire_avec_champs(sortie: str, fichier: str, url: str) -> tuple[list, list[str]]:
    brut = os.path.join(sortie, fichier)
    if not os.path.exists(brut):
        urllib.request.urlretrieve(url, brut)
    with open(brut, encoding='utf-8') as f:
        obj = json.load(f)
    return obj['data'], obj.get('fields') or []


def lire(sortie: str, fichier: str, url: str) -> list:
    return lire_avec_champs(sortie, fichier, url)[0]


def _col_index(fields: list[str] | None, comet: bool, sample_len: int) -> dict[str, int | None]:
    if fields:
        m = {name: i for i, name in enumerate(fields)}
        return {
            'pdes': m.get('pdes', 0),
            'name': m.get('name', 1),
            'a': m.get('a', 2),
            'e': m.get('e', 3),
            'i': m.get('i', 4),
            'om': m.get('om', 5),
            'w': m.get('w', 6),
            'ma': m.get('ma', 7),
            'epoch': m.get('epoch', 8),
            'mag': m.get('M1' if comet else 'H', 9),
            'q': m.get('q'),
            'tp': m.get('tp'),
            'prefix': m.get('prefix'),
        }
    if comet:
        if sample_len >= 13:
            return {'pdes': 0, 'name': 1, 'a': 2, 'e': 3, 'i': 4, 'om': 5, 'w': 6, 'ma': 7, 'epoch': 8, 'mag': 9, 'q': 10, 'tp': 11, 'prefix': 12}
        return {'pdes': 0, 'name': 1, 'a': 2, 'e': 3, 'i': 4, 'om': 5, 'w': 6, 'ma': 7, 'epoch': 8, 'mag': 9, 'q': None, 'tp': None, 'prefix': 10 if sample_len >= 11 else None}
    return {'pdes': 0, 'name': 1, 'a': 2, 'e': 3, 'i': 4, 'om': 5, 'w': 6, 'ma': 7, 'epoch': 8, 'mag': 9,
            'q': 10 if sample_len >= 11 else None, 'tp': 11 if sample_len >= 12 else None, 'prefix': None}


def elements(rows: list, comet: bool, fields: list[str] | None = None, inclure_ouvertes: bool = True):
    """Rend ([a, e, i, om, w, ma, date, H_ou_M1, q, tp], noms, nombre_ecarte) pour orbites elliptiques et ouvertes (e >= 1).

    Pour les comètes, conserve la magnitude totale M1 (colonne 9) lorsqu'elle est présente (sinon NaN -> MAG_INCONNUE = 99,0).
    """
    if not rows:
        return [np.array([], dtype=np.float64) for _ in range(10)], [], 0
    cmap = _col_index(fields, comet, len(rows[0]))

    def col(key: str) -> np.ndarray:
        k = cmap[key]
        if k is None:
            return np.full(len(rows), np.nan, dtype=np.float64)
        return np.array([float(r[k]) if k < len(r) and r[k] not in (None, '') else np.nan for r in rows], dtype=np.float64)

    a, e, inc, om, w, ma, ep, mag, q, tp = (col(k) for k in ('a', 'e', 'i', 'om', 'w', 'ma', 'epoch', 'mag', 'q', 'tp'))
    base = np.isfinite(e) & np.isfinite(inc) & np.isfinite(om) & np.isfinite(w) & np.isfinite(ep) & (e >= 0)
    ell = base & (e < 1.0) & np.isfinite(a) & (a > 0) & np.isfinite(ma)
    if inclure_ouvertes:
        has_q = np.isfinite(q) & (q > 0)
        has_neg_a = np.isfinite(a) & (a < 0)
        # Hyperbolique (e >= SEUIL_PARABOLIQUE) : a < 0 (ou q > 0) et ma ou tp connu.
        hyp = base & (e >= SEUIL_PARABOLIQUE) & (has_neg_a | has_q) & (np.isfinite(ma) | np.isfinite(tp))
        # Parabolique / quasi-parabolique (1 <= e < SEUIL_PARABOLIQUE) : q > 0 et tp connu (Barker).
        par = base & (e >= 1.0) & (e < SEUIL_PARABOLIQUE) & has_q & np.isfinite(tp)
        ok = ell | hyp | par
    else:
        ok = ell
    pk = cmap['prefix']
    if comet and pk is not None:
        ok &= np.array([pk >= len(r) or r[pk] != 'D' for r in rows])
    idx = np.where(ok)[0]
    p_k, n_k = cmap['pdes'], cmap['name']
    names = []
    for i in idx:
        pdes = str(rows[i][p_k])
        nom = rows[i][n_k] or ''
        if pdes in INTERSTELLAIRES:
            nom_uai, code_uai = INTERSTELLAIRES[pdes]
            names.append(f'{nom_uai}~{code_uai}~c')
        else:
            est_comete = comet or (e[i] >= 1.0)
            names.append(f'{nom}~{pdes}' + ('~c' if est_comete else ''))
    return [x[idx] for x in (a, e, inc, om, w, ma, ep, mag, q, tp)], names, int((~ok).sum())


def colonnes_univast1(a, e, inc, om, w, ma, ep, mag, q, tp, epoch: float) -> list[np.ndarray]:
    """Calcule les 10 colonnes float64 du format UNIVAST1 (Px, Py, Pz, Qx, Qy, Qz, e, M0, n, H) pour e < 1, e = 1 et e > 1."""
    a = np.asarray(a, dtype=np.float64)
    e = np.asarray(e, dtype=np.float64)
    inc = np.radians(np.asarray(inc, dtype=np.float64))
    om = np.radians(np.asarray(om, dtype=np.float64))
    w = np.radians(np.asarray(w, dtype=np.float64))
    ma_rad = np.radians(np.asarray(ma, dtype=np.float64))
    ep = np.asarray(ep, dtype=np.float64)
    mag = np.asarray(mag, dtype=np.float64)
    q = np.asarray(q, dtype=np.float64)
    tp = np.asarray(tp, dtype=np.float64)

    co, so, ci, si, cw, sw = np.cos(om), np.sin(om), np.cos(inc), np.sin(inc), np.cos(w), np.sin(w)
    px_u = co * cw - so * sw * ci
    py_u = so * cw + co * sw * ci
    pz_u = sw * si
    qx_u = -co * sw - so * cw * ci
    qy_u = -so * sw + co * cw * ci
    qz_u = cw * si

    ell = e < 1.0
    par = (e >= 1.0) & (e < SEUIL_PARABOLIQUE)
    hyp = e >= SEUIL_PARABOLIQUE

    scale_p = np.zeros_like(e)
    scale_q = np.zeros_like(e)
    e_out = e.copy()
    n_out = np.zeros_like(e)
    m0_out = np.zeros_like(e)

    if np.any(ell):
        ae = a[ell]
        ee = e[ell]
        ne = K_GAUSS / (ae ** 1.5)
        scale_p[ell] = ae
        scale_q[ell] = ae * np.sqrt(1.0 - ee * ee)
        n_out[ell] = ne
        m0_out[ell] = (ma_rad[ell] + ne * (epoch - ep[ell])) % (2.0 * math.pi)

    if np.any(par):
        qp = q[par]
        np_ = K_GAUSS / np.sqrt(2.0 * qp ** 3)
        scale_p[par] = qp
        scale_q[par] = 2.0 * qp
        e_out[par] = 1.0
        n_out[par] = np_
        m0_out[par] = np_ * (epoch - tp[par])

    if np.any(hyp):
        eh = e[hyp]
        ah = np.where(np.isfinite(a[hyp]) & (a[hyp] < 0), -a[hyp], q[hyp] / (eh - 1.0))
        nh = K_GAUSS / (ah ** 1.5)
        m_ep = np.where(np.isfinite(tp[hyp]), nh * (ep[hyp] - tp[hyp]), ma_rad[hyp])
        scale_p[hyp] = ah
        scale_q[hyp] = ah * np.sqrt(eh * eh - 1.0)
        n_out[hyp] = nh
        m0_out[hyp] = m_ep + nh * (epoch - ep[hyp])

    h_out = np.where(np.isfinite(mag), mag, MAG_INCONNUE)
    return [
        scale_p * px_u, scale_p * py_u, scale_p * pz_u,
        scale_q * qx_u, scale_q * qy_u, scale_q * qz_u,
        e_out, m0_out, n_out, h_out,
    ]


def position_conique(cols, i: int, jd: float, epoch: float) -> np.ndarray:
    """Position héliocentrique (UA) du corps i au jour julien jd : ellipse (e < 1), parabole (Barker, e = 1) ou hyperbole (e > 1)."""
    px, py, pz, qx, qy, qz, e, m0, n, _ = (float(c[i]) for c in cols)
    if e < 1.0:
        return position(cols, i, jd, epoch)
    M = m0 + n * (jd - epoch)
    if e < 1.0001:
        W = 1.5 * M
        U = abs(W) + math.sqrt(W * W + 1.0)
        Y = max(U, 1.0) ** (1.0 / 3.0)
        D = (1.0 if W >= 0.0 else -1.0) * (Y - 1.0 / Y)
        c, s = 1.0 - D * D, D
    else:
        H = math.asinh(M / e)
        for _ in range(30):
            dH = (e * math.sinh(H) - H - M) / max(e * math.cosh(H) - 1.0, 1e-12)
            H -= dH
            if abs(dH) < 1e-13:
                break
        half_s = math.sinh(0.5 * H)
        c = (e - 1.0) - 2.0 * half_s * half_s
        s = math.sinh(H)
    return np.array([px * c + qx * s, py * c + qy * s, pz * c + qz * s])


def main() -> None:
    sortie = sys.argv[1]
    rows_a, fields_a = lire_avec_champs(sortie, 'sbdb_asteroides.json', URL_AST)
    rows_c, fields_c = lire_avec_champs(sortie, 'sbdb_cometes.json', URL_COM)
    ast, names_a, ecartes_a = elements(rows_a, False, fields=fields_a, inclure_ouvertes=True)
    com, names_c, ecartes_c = elements(rows_c, True, fields=fields_c, inclure_ouvertes=True)

    # Regroupe les objets hyperboliques issus d'sbdb_asteroides.json (ex. 1I/'Oumuamua) avec les comètes/ouverts à la fin,
    # afin que tous les corps marqués « ~c » restent contigus à la fin du fichier (repérage GPU firstCometIndex).
    ast_ouvert = np.array([nm.endswith('~c') for nm in names_a], dtype=bool)
    if np.any(ast_ouvert):
        extra = [x[ast_ouvert] for x in ast]
        names_extra = [nm for nm, m in zip(names_a, ast_ouvert) if m]
        ast = [x[~ast_ouvert] for x in ast]
        names_a = [nm for nm, m in zip(names_a, ast_ouvert) if not m]
        com = [np.concatenate([x, y]) for x, y in zip(com, extra)]
        names_c += names_extra

    # Comètes périodiques : orbite à jour lue dans Horizons (cometes_horizons.py) quand elle existe.
    # Les comètes à orbite ouverte (e >= 1, dont 1I/2I/3I) ne sont pas dans cometes_horizons.json : on garde leur orbite SBDB.
    a_jour = 0
    hz_path = os.path.join(sortie, 'cometes_horizons.json')
    if os.path.exists(hz_path):
        with open(hz_path, encoding='utf-8') as f:
            hz = json.load(f)
        for k, nm in enumerate(names_c):
            el = hz['corps'].get(nm.split('~')[1])
            if el:
                for col_i, key in zip(range(6), ('A', 'EC', 'IN', 'OM', 'W', 'MA')):
                    com[col_i][k] = el[key]
                com[6][k] = hz['jd']
                a_jour += 1
        # Périodiques sans orbite à jour Horizons : écartées (écart jusqu'à 0,67 UA) ; ouvertes (e >= 1) : conservées.
        garde = np.array([(nm.split('~')[1] in hz['corps']) or (com[1][k] >= 1.0) for k, nm in enumerate(names_c)])
        ecartes_c += int((~garde).sum())
        com = [x[garde] for x in com]
        names_c = [nm for nm, g in zip(names_c, garde) if g]

    n_ast, n_com = len(names_a), len(names_c)
    n_com_ouvert = int(np.sum(com[1] >= 1.0)) if n_com else 0
    n_com_m1 = int(np.sum(np.isfinite(com[7]))) if n_com else 0
    a, e, inc, om, w, ma, ep, mag, q, tp = (np.concatenate([x, y]) for x, y in zip(ast, com))
    names = names_a + names_c
    vals, counts = np.unique(ep[np.isfinite(ep)], return_counts=True)
    epoch = float(vals[counts.argmax()])
    cols = colonnes_univast1(a, e, inc, om, w, ma, ep, mag, q, tp, epoch)

    path = os.path.join(sortie, 'asteroides.bin')
    with open(path, 'wb') as out:
        head = MAGIC + np.int64(len(a)).tobytes() + np.float64(epoch).tobytes()
        out.write(head + b'\0' * (ALIGN - len(head)))
        for c in cols:
            raw = c.astype('<f4').tobytes()
            out.write(raw + b'\0' * (-len(raw) % ALIGN))
    with open(os.path.join(sortie, 'asteroides_noms.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(names) + '\n')
    print(f'{n_ast} astéroïdes écrits ({ecartes_a} écartés) et {n_com} comètes/ouverts '
          f'(dont {n_com_ouvert} orbites ouvertes e >= 1, {n_com_m1} avec M1 mesurée, {ecartes_c} écartées) ; '
          f'{a_jour} comètes avec orbite à jour (Horizons) ; date commune JJ {epoch} ; {os.path.getsize(path) / 1e6:.1f} Mo')
    if '--controle' in sys.argv:
        here = os.path.dirname(os.path.abspath(__file__))
        with open(os.path.join(here, 'ref_asteroides.json'), encoding='utf-8') as f:
            ref = json.load(f)
        with open(os.path.join(here, 'ref_cometes.json'), encoding='utf-8') as f:
            refc = json.load(f)
        with open(os.path.join(ROOT, 'app', 'test', 'nbody_ref.json'), encoding='utf-8') as f:
            nb = json.load(f)['epoch']
        number = {nm.split('~')[1]: k for k, nm in enumerate(names)}
        c32 = [c.astype(np.float32) for c in cols]
        tests = [(num, ref['jd'], np.array(v), 0.002) for num, v in ref['corps'].items()]
        tests += [(num, nb[key]['jd'], np.array(nb[key]['r']) - np.array(nb['sun']['r']), 0.002)
                  for key, num in (('ceres', '1'), ('pallas', '2'), ('vesta', '4'), ('hygiea', '10'))]
        tests += [(num, refc['jd'], np.array(v), 0.0021) for num, v in refc['corps'].items()]
        good_all, judged = True, 0
        for num, jd, want, limit in tests:
            i = number.get(num)
            if limit > 0.002:      # comète : chercher parmi les comètes (« 1P » et l'astéroïde 1 ne se confondent pas, mais par sûreté)
                i = next((k for k in range(n_ast, len(names)) if names[k].split('~')[1] == num), None)
            if i is None:
                print(f'{num} : absent du catalogue')
                good_all = False
                continue
            dist = float(np.linalg.norm(position_conique(c32, i, jd, epoch) - want))
            good = dist < limit
            good_all &= good
            judged += 1
            print(f"{names[i]} au JJ {jd} : écart avec JPL Horizons {dist:.6f} UA ({dist * 149597870.7:.0f} km), "
                  f"date des éléments JJ {ep[i]:.1f} -> {'PASSE' if good else 'ÉCHEC'}")
        sys.exit(0 if good_all and judged >= 16 else 1)


if __name__ == '__main__':
    main()
