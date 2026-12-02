"""Filtre de Wiener des vitesses de Cosmicflows-4 (groupes), première version, et contrôle contre Courtois 2023.

Méthode (Zaroubi et al. 1999 ; Hoffman & Ribak 1991 pour la suite) [Certain pour la méthode] :
  u_i  = vitesse radiale propre mesurée du groupe i,
  C    = <u u> du modèle ΛCDM linéaire (Gorski 1988) + bruit N (erreur de distance + agitation non linéaire),
  v(x) = <v(x) u> C^-1 ... appliqué à (C + N)^-1 u.

Limites / options documentées [Certain] :
  - correction de biais de Malmquist sélectionnable via `MALMQUIST` : `'aucun'` (défaut), `'lognormal'`
    (espérance en espace log-normal E[ln d | DM] = ln d̂ + 3 Δ², cohérent avec Watkins & Feldman 2015 / Hoffman et al.
    2021) ou `'homogene'` (espérance linéaire E[d | DM] = d̂ exp(3,5 Δ²), Lynden-Bell et al. 1988) ;
  - groupes coupés à cz < CZ_MAX ;
  - P(k) via CAMB si installé, sinon Eisenstein & Hu sans oscillations (~5 %, signalé).

Sortie : donnees/contraint/cf4_wiener_v1.npz (ou $UNIVERS_CONTRAINT_RESULTATS) (grille 64³ de Courtois, cube de 1000 Mpc/h) + bilan de corrélation.
Usage : python cf4_wiener.py [CZ_MAX]
"""
import os
import sys
import time

import numpy as np
from astropy.io import fits
from scipy.linalg import cho_factor, cho_solve

from cosmo_lineaire import PLANCK18, CorrelationVitesses, Spectre, taux_croissance

C_KMS = 299792.458
H0_CF4 = float(os.environ.get("H0_CF4", "74.6"))  # zéro des modules de distance de CF4 (Tully et al. 2023) [Probable]
ESTIMATEUR = os.environ.get('ESTIMATEUR', 'ds')   # ds = Davis & Scrimgeour 2014 ; wf = Watkins & Feldman 2015
POSITION = os.environ.get('POSITION', 'd')        # d = distance mesurée ; cz = distance de vitesse
MALMQUIST = os.environ.get('MALMQUIST', 'aucun')  # aucun | lognormal | homogene
SIGMA_NL = 150.0         # agitation non linéaire résiduelle d'un groupe, km/s [Supposition, valeur courante]
LISSAGE = float(os.environ.get("LISSAGE", "5.0"))            # Mpc/h, coupe les échelles non linéaires du modèle [Supposition]
COTE, NGRILLE = 1000.0, 64
RAW = os.path.join(os.environ.get('LOCALAPPDATA', ''), 'univers-raw')
_ICI = os.path.dirname(os.path.abspath(__file__))
RESULTATS = (
    os.environ.get('UNIVERS_CONTRAINT_RESULTATS', '').strip()
    or (os.path.join(_ICI, 'resultats') if os.path.isdir(os.path.join(_ICI, 'resultats'))
        else os.path.join(os.path.dirname(os.path.dirname(_ICI)), 'donnees', 'contraint'))
)


def corriger_malmquist(d_l: np.ndarray, edm: np.ndarray, mode: str = 'aucun',
                       exposant_densite: float = 0.0) -> np.ndarray:
    """Applique la correction de biais de Malmquist aux distances de luminosité d_l (Mpc) d'erreur e_DM (mag).

    Avec Δ = (ln 10 / 5) e_DM l'écart-type de ln d et une densité radiale moyenne n(d) ∝ d^α (α = exposant_densite,
    0 pour un univers homogène en volume d² dd = d³ d ln d) :
      - mode='aucun'     : aucune correction (distance brute 10^((DM-25)/5)) ;
      - mode='lognormal' : d_corr = d_l * exp((3 + α) Δ²), espérance non biaisée en espace log-normal
                           E[ln d | d_obs] = ln d_obs + (3 + α) Δ² (médiane a posteriori ; Strauss & Willick 1995 ;
                           Hoffman et al. 2021) ;
      - mode='homogene'  : d_corr = d_l * exp((3,5 + α) Δ²), espérance linéaire E[d | d_obs] (Lynden-Bell et al. 1988).
    """
    d_l = np.asarray(d_l, dtype=np.float64)
    edm = np.asarray(edm, dtype=np.float64)
    if mode == 'aucun':
        return d_l.copy()
    delta = (np.log(10.0) / 5.0) * edm
    if mode == 'lognormal':
        return d_l * np.exp((3.0 + exposant_densite) * delta ** 2)
    if mode == 'homogene':
        return d_l * np.exp((3.5 + exposant_densite) * delta ** 2)
    raise ValueError(f"mode MALMQUIST inconnu : {mode!r} (attendu : 'aucun', 'lognormal' ou 'homogene')")


def lire_groupes(cz_max: float) -> dict:
    """Lit la table des groupes (VizieR J/ApJ/944/94/groups, tsv) ; positions supergalactiques en Mpc/h."""
    chemin = os.path.join(RAW, 'cf4groupes', 'groupes.tsv')
    lignes = [l for l in open(chemin, encoding='utf-8') if not l.startswith('#') and l.strip()]
    entete = lignes[0].rstrip('\n').split('\t')
    col = {n: i for i, n in enumerate(entete)}
    dm, edm, cz, sgl, sgb = [], [], [], [], []
    for l in lignes[3:]:
        c = l.rstrip('\n').split('\t')
        try:
            vals = [float(c[col[n]]) for n in ('DMzp', 'e_DMav', 'Vcmb', 'SGL', 'SGB')]
        except ValueError:
            continue
        if vals[0] <= 0 or vals[1] <= 0:
            continue
        for lst, v in zip((dm, edm, cz, sgl, sgb), vals):
            lst.append(v)
    dm, edm, cz, sgl, sgb = map(np.array, (dm, edm, cz, sgl, sgb))
    garde = cz < cz_max
    dm, edm, cz, sgl, sgb = dm[garde], edm[garde], cz[garde], sgl[garde], sgb[garde]

    d_l = 10.0 ** ((dm - 25.0) / 5.0)                                  # Mpc, distance de luminosité
    d_l = corriger_malmquist(d_l, edm, mode=MALMQUIST)
    q0 = 0.5 * PLANCK18['omega_m'] - (1.0 - PLANCK18['omega_m'])
    # d_L ≈ (c z / H0)(1 + (1 − q0) z / 2) : on résout pour z_cos (z < 0,05)
    a = (1.0 - q0) / 2.0
    x = d_l * H0_CF4 / C_KMS
    z_cos = (-1.0 + np.sqrt(1.0 + 4.0 * a * x)) / (2.0 * a)
    z_obs = cz / C_KMS
    u = C_KMS * (z_obs - z_cos) / (1.0 + z_cos)                       # Davis & Scrimgeour 2014
    d_com = d_l / (1.0 + z_cos) * H0_CF4 / 100.0                       # Mpc/h, comobile
    err = np.log(10.0) / 5.0 * edm * H0_CF4 * d_l / (1.0 + z_cos)
    if ESTIMATEUR == 'wf':
        # Watkins & Feldman 2015 : u = cz ln(cz / H0 d) a une erreur gaussienne (pas la différence cz − H0 d)
        czp = np.maximum(cz, 100.0)
        u = czp * np.log(czp / (H0_CF4 * d_l * (1.0 + z_cos)))
        err = czp * np.log(10.0) / 5.0 * edm
    if POSITION == 'cz':
        # place le groupe à sa distance de vitesse (cz/H0) : réduit le biais de Malmquist sur la position
        d_com = np.maximum(cz, 100.0) / 100.0
    if os.environ.get('MONOPOLE') == '1':
        # zéro de H0 ajusté (paramètre de nuisance, comme Lilow & Nusser 2021) : on retire u = ε·H·d au moindre carré pondéré
        wgt = 1.0 / (err ** 2 + SIGMA_NL ** 2)
        eps = np.sum(wgt * u * d_com) / np.sum(wgt * d_com ** 2)
        u = u - eps * d_com
        print(f'monopole retiré : {eps:+.3f} km/s par Mpc/h (H0 effectif ajusté)')
    l, b = np.radians(sgl), np.radians(sgb)
    n = np.stack([np.cos(b) * np.cos(l), np.cos(b) * np.sin(l), np.sin(b)], axis=1)
    return dict(pos=n * d_com[:, None], n=n, u=u, err=err, d=d_com)


def covariance_donnees(g: dict, corr: CorrelationVitesses) -> np.ndarray:
    pos, n = g['pos'], g['n']
    nb = len(pos)
    c = np.empty((nb, nb))
    for i0 in range(0, nb, 2000):
        dx = pos[i0:i0 + 2000, None, :] - pos[None, :, :]
        r = np.linalg.norm(dx, axis=2)
        par, perp = corr(r)
        with np.errstate(invalid='ignore', divide='ignore'):
            rh = np.where(r[..., None] > 0, dx / r[..., None], 0.0)
        ni = n[i0:i0 + 2000, None, :]
        nj = n[None, :, :]
        c[i0:i0 + 2000] = perp * np.sum(ni * nj, axis=2) + (par - perp) * np.sum(ni * rh, axis=2) * np.sum(nj * rh, axis=2)
    return c


def vitesses_grille(points: np.ndarray, g: dict, w: np.ndarray, corr: CorrelationVitesses) -> np.ndarray:
    v = np.zeros((len(points), 3))
    for i0 in range(0, len(points), 400):
        dx = points[i0:i0 + 400, None, :] - g['pos'][None, :, :]
        r = np.linalg.norm(dx, axis=2)
        par, perp = corr(r)
        with np.errstate(invalid='ignore', divide='ignore'):
            rh = np.where(r[..., None] > 0, dx / r[..., None], 0.0)
        rn = np.sum(rh * g['n'][None, :, :], axis=2)
        v[i0:i0 + 400] = (perp * w[None, :]) @ g['n'] + np.einsum('pj,pja->pa', (par - perp) * rn * w[None, :], rh)
    return v


def main() -> None:
    cz_max = float(sys.argv[1]) if len(sys.argv) > 1 else 8000.0
    t0 = time.time()
    g = lire_groupes(cz_max)
    print(f'groupes gardés : {len(g["u"])} (cz < {cz_max:.0f} km/s) ; vitesse moyenne {g["u"].mean():.0f} km/s')
    corr = CorrelationVitesses(Spectre(), taux_croissance(), lissage=LISSAGE)
    cov = covariance_donnees(g, corr)
    cov[np.diag_indices_from(cov)] += g['err'] ** 2 + SIGMA_NL ** 2
    w = cho_solve(cho_factor(cov, lower=True), g['u'])
    print(f'filtre résolu en {time.time() - t0:.0f} s')

    # Grille de Courtois 2023 : cube de 1000 Mpc/h, observateur au centre ; on ne calcule que r < 100 Mpc/h.
    centres = -COTE / 2 + (np.arange(NGRILLE) + 0.5) * COTE / NGRILLE
    gx, gy, gz = np.meshgrid(centres, centres, centres, indexing='ij')
    pts = np.stack([gx.ravel(), gy.ravel(), gz.ravel()], axis=1)
    dedans = np.linalg.norm(pts, axis=1) < 100.0
    v = vitesses_grille(pts[dedans], g, w, corr)
    print(f'vitesses sur {dedans.sum()} cases en {time.time() - t0:.0f} s')

    ref = fits.getdata(os.path.join(RAW, 'cf4grid', 'CF4_new_64-z008_velocity.fits')).astype(float)
    # Ordre des axes du fichier : on teste les 6 permutations et les signes, on garde la meilleure (contrôle d'orientation).
    import itertools
    meilleur = None
    for perm in itertools.permutations(range(3)):
        refp = np.transpose(ref, (0,) + tuple(1 + p for p in perm)).reshape(3, -1)[:, dedans]
        for comp in itertools.permutations(range(3)):
            cc = [np.corrcoef(v[:, a], refp[comp[a]])[0, 1] for a in range(3)]
            s = np.mean(np.abs(cc))
            if meilleur is None or s > meilleur[0]:
                meilleur = (s, perm, comp, cc)
    s, perm, comp, cc = meilleur
    print(f'corrélation avec Courtois 2023 (r < 100 Mpc/h) : SGX {cc[0]:+.3f}  SGY {cc[1]:+.3f}  SGZ {cc[2]:+.3f}')
    print(f'  axes de grille {perm}, composantes {comp}')
    os.makedirs(RESULTATS, exist_ok=True)
    np.savez_compressed(os.path.join(RESULTATS, 'cf4_wiener_v1.npz'), points=pts[dedans], v=v, w=w, cz_max=cz_max,
                        correlation=np.array(cc), perm=np.array(perm), comp=np.array(comp))


if __name__ == '__main__':
    main()
