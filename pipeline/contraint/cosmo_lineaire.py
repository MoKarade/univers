"""Cosmologie linéaire pour le départ contraint (Planck 2018, énergie noire et rayonnement inclus).

Fournit :
  - le spectre de puissance linéaire P(k) à z = 0 : via CAMB (solveur de Boltzmann exact, si installé) ou repli
    explicite vers Eisenstein & Hu 1998 « sans oscillations » (normalisé à sigma8, avertissement explicite de l'écart
    ~5 % et de l'absence d'oscillations BAO) ;
  - la densité de rayonnement omega_r(c) (photons à T_CMB + 3,046 neutrinos sans masse : Omega_r h² = 4,1837e-5,
    identique à natif/src/cosmologie.h) ;
  - le facteur de croissance linéaire D(z)/D(0) par résolution exacte de l'EDO linéaire avec rayonnement (effet
    Mészáros, évitant le biais de ~2 % à z_in = 99 dû à l'omission de Omega_r) ;
  - le taux de croissance f(z) ≈ Omega_m(z)^0,55 (Linder 2005, ΛCDM plat avec rayonnement) ;
  - les fonctions de corrélation des vitesses Psi_par(r) et Psi_perp(r) (Gorski 1988),
    utilisées par le filtre de Wiener des vitesses de Cosmicflows-4.

Note de cohérence Planck 2018 :
  - PLANCK18 (TT,TE,EE+lowE+lensing+BAO, tableau 2 dernière colonne : h = 0,6766, Omega_m = 0,3111) est la référence
    historique des réalisations contraintes (genetIC / Courtois 2023) ;
  - PLANCK18_BASE (TT,TE,EE+lowE+lensing, tableau 2 col. 5 : h = 0,674, Omega_m = 0,315) correspond exactement à
    pipeline/constantes/univers.json et natif/src/cosmologie.h.

Unités : distances en Mpc/h, k en h/Mpc, vitesses en km/s (H0 = 100 h km/s/Mpc).
"""
import warnings

import numpy as np
from scipy.integrate import solve_ivp

# Planck 2018 (TT,TE,EE+lowE+lensing+BAO, tableau 2, dernière colonne)
PLANCK18 = dict(omega_m=0.3111, omega_b=0.0490, h=0.6766, n_s=0.9665, sigma8=0.8102, t_cmb=2.7255, n_eff=3.046)
# Planck 2018 base sans BAO (cohérent avec pipeline/constantes/univers.json et natif/src/cosmologie.h)
PLANCK18_BASE = dict(omega_m=0.3150, omega_b=0.0493, h=0.6740, n_s=0.9649, sigma8=0.8111, t_cmb=2.7255, n_eff=3.046)

# Constante de rayonnement : photons T_CMB = 2,7255 K et N_eff = 3,046 neutrinos sans masse -> Omega_r h² = 4,1837e-5
OMEGA_GAMMA_H2_27255 = 2.4728e-5
AVERTISSEMENT_EH = (
    "CAMB absent : repli sur Eisenstein & Hu 1998 sans oscillations (~5 % d'écart sur P(k), pas d'oscillations BAO)."
)


def omega_r(c=PLANCK18) -> float:
    """Densité de rayonnement aujourd'hui Ω_r = Ω_γ (1 + 0,2271073 N_eff) / h² (identique à natif/src/cosmologie.h)."""
    t_cmb = c.get('t_cmb', 2.7255)
    n_eff = c.get('n_eff', 3.046)
    h = c['h']
    og_h2 = OMEGA_GAMMA_H2_27255 * (t_cmb / 2.7255) ** 4
    or_h2 = og_h2 * (1.0 + (7.0 / 8.0) * (4.0 / 11.0) ** (4.0 / 3.0) * n_eff)
    return float(or_h2 / (h * h))


def camb_disponible() -> bool:
    """Indique si le solveur de Boltzmann CAMB est installé dans l'environnement Python courant."""
    try:
        import camb  # noqa: F401
        return True
    except ImportError:
        return False


def _spectre_camb(k, c):
    """Calcule P(k, z=0) linéaire exact avec CAMB (h^-3 Mpc^3 pour k en h/Mpc)."""
    import camb
    pars = camb.CAMBparams()
    h = c['h']
    ombh2 = c['omega_b'] * h * h
    omch2 = (c['omega_m'] - c['omega_b']) * h * h
    pars.set_cosmology(H0=100.0 * h, ombh2=ombh2, omch2=omch2, mnu=0.0, omk=0.0, TCMB=c.get('t_cmb', 2.7255))
    pars.InitPower.set_params(As=2.1e-9, ns=c['n_s'])
    pars.set_matter_power(redshifts=[0.0], kmax=max(float(np.max(k)) * h * 1.1, 10.0))
    res = camb.get_results(pars)
    kh, _, pk = res.get_matter_power_spectrum(minkh=float(np.min(k)), maxkh=float(np.max(k)), npoints=len(k))
    s8_camb = float(res.get_sigma8_0())
    pk_interp = np.exp(np.interp(np.log(k), np.log(kh), np.log(np.maximum(pk[0], 1e-30))))
    return pk_interp * (c['sigma8'] / s8_camb) ** 2


def transfert_eh_sans_oscillations(k, c=PLANCK18):
    """Fonction de transfert d'Eisenstein & Hu 1998, éq. 26-31 (forme lissée). k en h/Mpc."""
    om, ob, h = c['omega_m'], c['omega_b'], c['h']
    theta = c['t_cmb'] / 2.7
    omh2, obh2 = om * h * h, ob * h * h
    fb = ob / om
    s = 44.5 * np.log(9.83 / omh2) / np.sqrt(1.0 + 10.0 * obh2 ** 0.75)          # Mpc
    alpha = 1.0 - 0.328 * np.log(431.0 * omh2) * fb + 0.38 * np.log(22.3 * omh2) * fb * fb
    kmpc = k * h                                                                   # 1/Mpc
    gamma_eff = om * h * (alpha + (1.0 - alpha) / (1.0 + (0.43 * kmpc * s) ** 4))
    q = k * theta * theta / gamma_eff
    l0 = np.log(2.0 * np.e + 1.8 * q)
    c0 = 14.2 + 731.0 / (1.0 + 62.5 * q)
    return l0 / (l0 + c0 * q * q)


def _fenetre_chapeau(x):
    x = np.asarray(x, dtype=float)
    out = np.ones_like(x)
    m = x > 1e-4
    xm = x[m]
    out[m] = 3.0 * (np.sin(xm) - xm * np.cos(xm)) / xm ** 3
    return out


class Spectre:
    """P(k) linéaire à z = 0, normalisé à sigma8, tabulé en log k.

    methode :
      - 'auto' (défaut) : utilise CAMB s'il est installé, sinon bascule vers Eisenstein & Hu 1998 avec avertissement explicite ;
      - 'camb' : exige CAMB (lève ImportError s'il est absent, jamais de repli silencieux) ;
      - 'eh'   : force Eisenstein & Hu 1998 sans oscillations (~5 % d'écart sur P(k)).
    """

    def __init__(self, c=PLANCK18, kmin=1e-5, kmax=50.0, n=6000, methode='auto', avertir=True):
        if methode not in ('auto', 'camb', 'eh'):
            raise ValueError(f"méthode de spectre inconnue : {methode}")
        self.c = c
        self.k = np.logspace(np.log10(kmin), np.log10(kmax), n)
        self.avertissement = None
        utiliser_camb = methode == 'camb' or (methode == 'auto' and camb_disponible())
        if utiliser_camb:
            if not camb_disponible():
                raise ImportError("CAMB demandé explicitement (methode='camb') mais non installé : pip install camb")
            self.p = _spectre_camb(self.k, c)
            self.methode = 'camb'
        else:
            brut = self.k ** c['n_s'] * transfert_eh_sans_oscillations(self.k, c) ** 2
            s8 = np.sqrt(self._sigma2(brut, 8.0))
            self.p = brut * (c['sigma8'] / s8) ** 2
            self.methode = 'eisenstein_hu'
            self.avertissement = AVERTISSEMENT_EH
            if methode == 'auto' and avertir:
                warnings.warn(AVERTISSEMENT_EH, UserWarning, stacklevel=2)

    def _sigma2(self, p, r):
        w = _fenetre_chapeau(self.k * r)
        return np.trapezoid(p * w * w * self.k ** 3, np.log(self.k)) / (2.0 * np.pi ** 2)

    def sigma(self, r):
        return np.sqrt(self._sigma2(self.p, r))

    def __call__(self, k):
        return np.exp(np.interp(np.log(k), np.log(self.k), np.log(self.p)))


def facteur_croissance(z: float, c=PLANCK18, avec_rayonnement: bool = True) -> float:
    """Facteur de croissance linéaire D(z)/D(0) en ΛCDM plat par résolution exacte de l'EDO linéaire :
        D'' + (2 + d ln E / d ln a) D' - (3/2) Ω_m(a) D = 0   (dérivées par rapport à ln a).

    Avec avec_rayonnement=True (défaut) : inclut Ω_r = omega_r(c) et Ω_Λ = 1 - Ω_m - Ω_r (effet Mészáros en ère de
    rayonnement, corrigeant le biais ~2 % à z_in = 99 dû à l'omission de Ω_r dans l'intégrale de Heath pure matière+Λ).
    """
    if z == 0.0:
        return 1.0
    if z < 0.0:
        raise ValueError(f'z doit être >= 0, reçu {z}')
    om = float(c['omega_m'])
    orad = omega_r(c) if avec_rayonnement else 0.0
    ol = 1.0 - om - orad
    a_cible = 1.0 / (1.0 + float(z))
    if orad > 0.0:
        a_eq = orad / om
        a0 = min(1e-6, 0.01 * a_eq, 0.01 * a_cible)
        # Solution analytique de Mészáros en domination du rayonnement (a << a_eq) : D(a) = 1 + 1,5 a / a_eq
        y0 = [1.0 + 1.5 * a0 / a_eq, 1.5 * a0 / a_eq]
    else:
        a0 = min(1e-6, 0.01 * a_cible)
        # En domination de matière pure : D(a) ∝ a -> dD/d(ln a) = D
        y0 = [a0, a0]

    def rhs(lna, y):
        a = np.exp(lna)
        inv_a3 = 1.0 / (a * a * a)
        rad_t = orad * inv_a3 / a
        mat_t = om * inv_a3
        e2 = rad_t + mat_t + ol
        dln_e = (-2.0 * rad_t - 1.5 * mat_t) / e2
        om_a = mat_t / e2
        return [y[1], -(2.0 + dln_e) * y[1] + 1.5 * om_a * y[0]]

    sol = solve_ivp(rhs, [np.log(a0), 0.0], y0, t_eval=[np.log(a_cible), 0.0], rtol=1e-11, atol=1e-13)
    if not sol.success:
        raise RuntimeError(f'échec résolution EDO croissance linéaire : {sol.message}')
    return float(sol.y[0, 0] / sol.y[0, 1])


def taux_croissance(c=PLANCK18, z=0.0, avec_rayonnement: bool = False):
    """f(z) ≈ Omega_m(z)^0,55 pour ΛCDM plat (constante cosmologique et rayonnement optionnel comptés)."""
    a3 = (1.0 + z) ** 3
    orad = omega_r(c) if avec_rayonnement else 0.0
    ol = 1.0 - c['omega_m'] - orad
    om_z = c['omega_m'] * a3 / (orad * (1.0 + z) ** 4 + c['omega_m'] * a3 + ol)
    return om_z ** 0.55


def _j0(x):
    return np.sinc(x / np.pi)


def _j1_sur_x(x):
    """j1(x)/x, développé en série près de 0 (vaut 1/3 en 0)."""
    x = np.asarray(x, dtype=float)
    out = np.full_like(x, 1.0 / 3.0)
    m = x > 1e-3
    xm = x[m]
    out[m] = (np.sin(xm) / xm - np.cos(xm)) / xm ** 2
    small = ~m
    out[small] = 1.0 / 3.0 - x[small] ** 2 / 30.0
    return out


class CorrelationVitesses:
    """Psi_par(r) et Psi_perp(r) (Gorski 1988), tabulés puis interpolés.

    <v_i(x) v_j(x+r)> = Psi_perp(r) δ_ij + (Psi_par(r) − Psi_perp(r)) r̂_i r̂_j.
    Filtre gaussien optionnel (lissage des petites échelles non linéaires), rayon en Mpc/h.
    """

    def __init__(self, spectre, f, lissage=0.0, rmax=1500.0, n=4000):
        k = spectre.k
        pk = spectre.p * np.exp(-(k * lissage) ** 2)
        pref = (100.0 * f) ** 2 / (2.0 * np.pi ** 2)
        self.r = np.concatenate([[0.0], np.logspace(-2, np.log10(rmax), n)])
        lnk = np.log(k)
        perp, par = [], []
        for r in self.r:
            kr = k * r
            j1x = _j1_sur_x(kr)
            perp.append(np.trapezoid(pk * j1x * k, lnk))
            par.append(np.trapezoid(pk * (_j0(kr) - 2.0 * j1x) * k, lnk))
        self.perp = pref * np.array(perp)
        self.par = pref * np.array(par)

    def __call__(self, r):
        r = np.asarray(r)
        return np.interp(r, self.r, self.par), np.interp(r, self.r, self.perp)


class CorrelationDensite:
    """Corrélations du contraste lissé δ_s (P_s = P·exp(−k²R²)) avec lui-même et avec la vitesse.

    xi(r) = <δ_s(x) δ_s(x+r)> = ∫ k² dk/(2π²) P_s j0(kr)
    g(r)  : <δ_s(x) v_s(x+r)> = −f H r̂ g(r),  g(r) = ∫ k dk/(2π²) P_s j1(kr)   (vitesse dirigée vers la surdensité)
    """

    def __init__(self, spectre, f, lissage=0.0, rmax=1500.0, n=4000):
        k = spectre.k
        pk = spectre.p * np.exp(-(k * lissage) ** 2)
        self.f = f
        self.r = np.concatenate([[0.0], np.logspace(-2, np.log10(rmax), n)])
        lnk = np.log(k)
        xi, gg = [], []
        for r in self.r:
            kr = k * r
            xi.append(np.trapezoid(pk * _j0(kr) * k ** 3, lnk))
            gg.append(np.trapezoid(pk * _j1_sur_x(kr) * kr * k ** 2, lnk))
        self.xi = np.array(xi) / (2.0 * np.pi ** 2)
        self.g = np.array(gg) / (2.0 * np.pi ** 2)

    def __call__(self, r):
        r = np.asarray(r)
        return np.interp(r, self.r, self.xi), np.interp(r, self.r, self.g)
