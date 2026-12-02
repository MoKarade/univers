"""Contrôles de cosmo_lineaire.py (python -m pytest pipeline/contraint)."""
import numpy as np

from cosmo_lineaire import PLANCK18, CorrelationVitesses, Spectre, taux_croissance


def test_sigma8_normalise():
    s = Spectre()
    assert abs(s.sigma(8.0) - PLANCK18['sigma8']) < 1e-3


def test_taux_croissance_planck():
    # Omega_m^0,55 avec Omega_m = 0,3111 : 0,526 [calcul direct]
    assert abs(taux_croissance() - 0.3111 ** 0.55) < 1e-12


def test_correlation_isotrope_en_zero():
    c = CorrelationVitesses(Spectre(), taux_croissance())
    par, perp = c(0.0)
    assert abs(par - perp) / perp < 1e-3          # en r = 0 la corrélation est isotrope
    sigma_1d = np.sqrt(perp)
    # dispersion linéaire d'une composante : quelques centaines de km/s en ΛCDM [Probable : ~250-350]
    assert 200.0 < sigma_1d < 450.0


def test_j1_sur_x_exact():
    from cosmo_lineaire import _j1_sur_x
    from scipy.special import spherical_jn
    x = np.array([1e-4, 0.01, 0.5, 3.0, 40.0])
    assert np.allclose(_j1_sur_x(x), spherical_jn(1, x) / x, rtol=1e-6, atol=1e-12)


def test_correlation_bornee():
    # |Psi(r)| ne peut pas dépasser Psi(0) (inégalité de Cauchy-Schwarz)
    c = CorrelationVitesses(Spectre(), taux_croissance())
    r = np.array([0.5, 5.0, 30.0, 100.0, 500.0])
    par, perp = c(r)
    p0 = c(0.0)[1]
    assert np.all(np.abs(par) <= p0 * 1.0001) and np.all(np.abs(perp) <= p0 * 1.0001)


def test_correlation_decroit():
    c = CorrelationVitesses(Spectre(), taux_croissance())
    par, perp = c(np.array([1.0, 50.0, 200.0]))
    assert perp[0] > perp[1] > perp[2]


def test_densite_variance_lissee():
    # xi(0) avec lissage gaussien 8 Mpc/h doit être proche de sigma8² (fenêtres différentes : ±20 %) [Probable]
    from cosmo_lineaire import CorrelationDensite
    c = CorrelationDensite(Spectre(), taux_croissance(), lissage=8.0 / np.sqrt(5.0))
    xi0, g0 = c(0.0)
    assert 0.6 < xi0 / PLANCK18['sigma8'] ** 2 < 1.4
    assert abs(g0) < 1e-6                     # pas de corrélation densité-vitesse à distance nulle


def test_croissance_lineaire_avec_rayonnement():
    """Vérifie D(z=99)/D(0) avec rayonnement Ω_r (effet Mészáros) vs sans rayonnement et vs Heath 1977."""
    from scipy.integrate import quad
    from cosmo_lineaire import PLANCK18_BASE, facteur_croissance, omega_r
    from exporter_genetic import croissance

    # Ω_r cohérent avec natif/src/cosmologie.h (4,1837e-5 / h²)
    or_base = omega_r(PLANCK18_BASE)
    assert abs(or_base - 4.1837e-5 / (0.674 ** 2)) / or_base < 1e-3

    # Sans rayonnement, l'EDO exacte doit reproduire l'intégrale de Heath 1977 à < 1e-5 près
    om = PLANCK18['omega_m']
    def heath_sans_rad(z):
        def d(a):
            e = np.sqrt(om / a ** 3 + 1.0 - om)
            return e * quad(lambda x: 1.0 / (x * np.sqrt(om / x ** 3 + 1.0 - om)) ** 3, 1e-8, a)[0]
        return d(1.0 / (1.0 + z)) / d(1.0)

    d_ode_sans = facteur_croissance(99.0, PLANCK18, avec_rayonnement=False)
    d_heath = heath_sans_rad(99.0)
    assert abs(d_ode_sans / d_heath - 1.0) < 1e-5

    # Avec rayonnement (défaut) : effet Mészáros ralentit la croissance à haut z -> D(99)/D(0) est ~1,9 % plus grand
    d_avec = croissance(99.0)
    assert abs(d_avec - facteur_croissance(99.0, PLANCK18, avec_rayonnement=True)) < 1e-12
    ecart_rel = d_avec / d_ode_sans - 1.0
    assert 0.015 < ecart_rel < 0.025
    assert facteur_croissance(0.0) == 1.0


def test_spectre_camb_ou_fallback_avertissement():
    """Si CAMB est absent, methode='auto' avertit explicitement (pas de repli silencieux) et methode='camb' lève ImportError."""
    import warnings
    from cosmo_lineaire import AVERTISSEMENT_EH, camb_disponible

    if camb_disponible():
        s = Spectre(methode='auto')
        assert s.methode == 'camb' and s.avertissement is None
    else:
        with warnings.catch_warnings(record=True) as w:
            warnings.simplefilter('always')
            s = Spectre(methode='auto', avertir=True)
            assert s.methode == 'eisenstein_hu'
            assert s.avertissement == AVERTISSEMENT_EH
            assert any('Eisenstein' in str(item.message) for item in w)
        try:
            Spectre(methode='camb')
            assert False, "methode='camb' sans CAMB installé doit lever ImportError"
        except ImportError:
            pass


def test_malmquist_cf4_wiener():
    """Contrôle les trois modes de correction de Malmquist dans cf4_wiener.py : aucun, lognormal, homogene."""
    from cf4_wiener import corriger_malmquist

    d_l = np.array([10.0, 50.0, 100.0])
    edm = np.array([0.1, 0.2, 0.4])
    delta = (np.log(10.0) / 5.0) * edm

    d_aucun = corriger_malmquist(d_l, edm, mode='aucun')
    d_log = corriger_malmquist(d_l, edm, mode='lognormal')
    d_hom = corriger_malmquist(d_l, edm, mode='homogene')

    assert np.allclose(d_aucun, d_l)
    assert np.allclose(d_log, d_l * np.exp(3.0 * delta ** 2))
    assert np.allclose(d_hom, d_l * np.exp(3.5 * delta ** 2))
    # Ordre strict pour edm > 0 : d_aucun < d_lognormal < d_homogene
    assert np.all(d_aucun < d_log) and np.all(d_log < d_hom)

    try:
        corriger_malmquist(d_l, edm, mode='invalide')
        assert False, "un mode MALMQUIST invalide doit lever ValueError"
    except ValueError:
        pass
