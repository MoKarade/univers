#!/usr/bin/env python3
"""Comparaison quantitative GazThermique (gaz_cpu.py + gaz_physique.py) vs GIZMO (MFM + COOLING + GALSF).

Lit les conditions initiales partagées (`disque_arbitrage_ics.npz`) et les instantanés GIZMO
(`gizmo_resultats.npz`) produits par `pipeline/arbitres/wsl/gizmo_vs_gaz_thermique.sh`, puis exécute
sur processeur (100 % CPU, zéro GPU) trois simulations sur les mêmes particules initiales :
  1. GazThermique SANS rétroaction SN (comparaison hydro + refroidissement + naissance d'étoiles à armes égales avec GIZMO) ;
  2. GazThermique AVEC rétroaction SN (Dalla Vecchia & Schaye 2012, réserve exacte, gaz_physique.py) ;
  3. Contrôle adiabatique pur (gaz_cpu.sph, energie='monaghan', sans refroidissement ni SF) pour mesurer la
     conservation d'énergie mécanique + interne.

Usage : python pipeline/arbitres/comparer_gizmo_gaz.py [dossier_banc] [sortie.json]
"""
import sys as _sys
_sys.stdout.reconfigure(encoding='utf-8')
import json
import math
import os
import sys
import time

import numpy as np
from scipy.spatial import cKDTree

ICI = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(ICI))
sys.path.insert(0, os.path.join(ROOT, 'pipeline', 'fusion'))

import gaz_cpu as gcpu
import gaz_physique as gp

G = 4.30091e-6                  # kpc (km/s)^2 / M_sun
T_UNIT_MA = 977.79222168        # Ma par unité de temps kpc/(km/s)
NH_PAR_MSOL_KPC3 = 0.76 * 40.46e-9
SEUIL_NH = 0.1                  # cm^-3 (identique à gaz_galaxie.py et CritPhysDensity GIZMO)
EFFICACITE = 0.01               # par temps de chute libre (identique à gaz_galaxie.py et SfEffPerFreeFall GIZMO)
C_SEUIL2 = 54.2                 # (km/s)^2 (pression effective Schaye & Dalla Vecchia 2008)
U_PLANCHER = gp.T_PLANCHER / gp.K_PAR_U
ERG_PAR_MU = gp.M_SOL * 1.0e10
H_MIN, H_MAX = 0.02, 2.0
COURANT = 0.3
EPS_GAZ, EPS_HALO = 0.05, 0.20  # kpc (identiques à SofteningGas et Softening_Type1 de GIZMO)
ANNEAUX = [(0.0, 2.0), (2.0, 4.0), (4.0, 6.0), (6.0, 9.0), (9.0, 14.0)]


def gravite_directe(pos: np.ndarray, m: np.ndarray, eps: np.ndarray, bloc: int = 512) -> tuple[np.ndarray, np.ndarray]:
    """Gravité newtonienne directe adoucie (Plummer) O(N²) en double précision, par blocs mémoire."""
    n = len(pos)
    acc = np.zeros((n, 3), dtype=np.float64)
    phi = np.zeros(n, dtype=np.float64)
    eps2 = eps * eps
    gm = G * m
    for i0 in range(0, n, bloc):
        i1 = min(i0 + bloc, n)
        dx = pos[None, :, :] - pos[i0:i1, None, :]          # (b, n, 3) : vers j depuis i
        r2 = np.sum(dx * dx, axis=2)
        e2 = 0.5 * (eps2[i0:i1, None] + eps2[None, :])
        denom = np.sqrt(r2 + e2)
        # Annuler l'auto-interaction i == j avant division (évite RuntimeWarning si eps == 0)
        idx = np.arange(i0, i1)
        denom[np.arange(i1 - i0), idx] = 1.0
        inv_r = 1.0 / denom
        inv_r[np.arange(i1 - i0), idx] = 0.0
        inv_r3 = inv_r * inv_r * inv_r
        acc[i0:i1] = np.einsum('ij,ija->ia', gm[None, :] * inv_r3, dx)
        phi[i0:i1] = -np.sum(gm[None, :] * inv_r, axis=1)
    return acc, phi


def plancher_u(u: np.ndarray, rho: np.ndarray, avec_eos: bool = True) -> np.ndarray:
    """Plancher thermique à 10^4 K + équation d'état effective (Schaye & Dalla Vecchia 2008) au-dessus de SEUIL_NH."""
    u_min = np.full_like(u, U_PLANCHER)
    if avec_eos:
        nh = np.maximum(rho, 0.0) * NH_PAR_MSOL_KPC3
        u_eos = C_SEUIL2 * np.cbrt(np.maximum(nh / SEUIL_NH, 1e-30)) / (gp.GAMMA - 1.0)
        u_min = np.maximum(u_min, np.where(nh > SEUIL_NH, u_eos, 0.0))
    return np.maximum(u, u_min)


def temperature_gizmo_k(u_kms2: np.ndarray, ne: np.ndarray | None = None) -> np.ndarray:
    """Convertit l'énergie interne GIZMO ((km/s)²) en température (K) avec poids moléculaire moyen exact."""
    Xh = 0.76
    y_he = (1.0 - Xh) / (4.0 * Xh)
    if ne is not None:
        mu = (1.0 + 4.0 * y_he) / (1.0 + y_he + ne)
    else:
        mu = np.full_like(u_kms2, gp.MU)
    return (gp.GAMMA - 1.0) * mu * gp.M_P * 1.0e10 / gp.K_B * u_kms2


def profils_radiaux(pos_g: np.ndarray, vel_g: np.ndarray, m_g: np.ndarray, rho_g: np.ndarray, T_g: np.ndarray) -> list[dict]:
    """Profils radiaux (densité volumique n_H, densité surfacique Σ, température T, épaisseur |z|, v_phi)."""
    if len(pos_g) == 0:
        return []
    R = np.hypot(pos_g[:, 0], pos_g[:, 1])
    vphi = (pos_g[:, 0] * vel_g[:, 1] - pos_g[:, 1] * vel_g[:, 0]) / np.maximum(R, 1e-9)
    nh = rho_g * NH_PAR_MSOL_KPC3
    out = []
    for r0, r1 in ANNEAUX:
        sel = (R >= r0) & (R < r1)
        n = int(sel.sum())
        aire = math.pi * (r1 * r1 - r0 * r0)
        if n == 0:
            out.append(dict(r=[r0, r1], n=0, sigma_msol_kpc2=0.0, nh_med=0.0, T_med=0.0, T_q25=0.0, T_q75=0.0,
                            frac_chaud_1e5=0.0, hz_med_kpc=0.0, vphi_med_kms=0.0))
            continue
        out.append(dict(
            r=[r0, r1], n=n,
            sigma_msol_kpc2=float(m_g[sel].sum() / aire),
            nh_med=float(np.median(nh[sel])),
            T_med=float(np.median(T_g[sel])),
            T_q25=float(np.percentile(T_g[sel], 25)),
            T_q75=float(np.percentile(T_g[sel], 75)),
            frac_chaud_1e5=float((T_g[sel] > 1e5).mean()),
            hz_med_kpc=float(np.median(np.abs(pos_g[sel, 2]))),
            vphi_med_kms=float(np.median(vphi[sel])),
        ))
    return out


def simuler_gaz_thermique(ic: dict, duree_ma: float = 50.0, dt_ma: float = 1.0,
                          avec_refroidissement: bool = True, avec_sf: bool = True,
                          avec_sn: bool = False, avec_eos: bool = True,
                          graine: int = 20261202) -> dict:
    """Exécute GazThermique sur CPU (gaz_cpu.sph Monaghan + gaz_physique.Refroidissement + SF/SN)."""
    t0_wall = time.time()
    rng = np.random.default_rng(graine)
    pos_g = ic['pos_g'].astype(np.float64).copy()
    vel_g = ic['vel_g'].astype(np.float64).copy()
    m_g = ic['m_g'].astype(np.float64).copy()
    u_g = ic['u_g'].astype(np.float64).copy()
    pos_h = ic['pos_h'].astype(np.float64).copy()
    vel_h = ic['vel_h'].astype(np.float64).copy()
    m_h = ic['m_h'].astype(np.float64).copy()

    ng, nh_part = len(pos_g), len(pos_h)
    n_tot = ng + nh_part
    pos = np.vstack([pos_g, pos_h])
    vel = np.vstack([vel_g, vel_h])
    m = np.concatenate([m_g, m_h])
    eps = np.concatenate([np.full(ng, EPS_GAZ), np.full(nh_part, EPS_HALO)])
    kind = np.concatenate([np.full(ng, 3, dtype=np.int32), np.zeros(nh_part, dtype=np.int32)])  # 3=gaz, 0=halo, 5=étoile née
    u = np.concatenate([u_g, np.zeros(nh_part)])
    h = np.full(n_tot, 0.35, dtype=np.float64)
    rho = np.zeros(n_tot, dtype=np.float64)
    naissance_ma = np.full(n_tot, np.nan, dtype=np.float64)
    reserve = np.zeros(n_tot, dtype=np.float64)

    refroid = gp.Refroidissement('ne_ni')
    explo = gp.Explosions()

    dt = dt_ma / T_UNIT_MA
    n_pas = int(round(duree_ma / dt_ma))

    # État initial : densité SPH + gravité
    est_gaz = kind == 3
    r0 = gcpu.sph(pos[est_gaz], vel[est_gaz], m[est_gaz], h[est_gaz], u=u[est_gaz],
                  gamma=gp.GAMMA, h_min=H_MIN, h_max=H_MAX, passes=3, energie='monaghan')
    h[est_gaz], rho[est_gaz] = r0['h'], r0['rho']
    acc_sph = r0['acc']; du_sph = r0['dudt']; taux = float((r0['vsig'] / r0['h']).max())
    acc_grav, phi = gravite_directe(pos, m, eps)

    def energie_totale():
        ek = 0.5 * float(np.sum(m * np.sum(vel * vel, axis=1)))
        ep = 0.5 * float(np.sum(m * phi))
        eg = float(np.sum(m[kind == 3] * u[kind == 3]))
        return ek, ep, eg

    ek0, ep0, eg0 = energie_totale()
    e0 = ek0 + ep0 + eg0
    e_ray_erg = 0.0
    e_plancher_erg = 0.0
    e_sn_lib_erg = 0.0
    e_sn_dep_erg = 0.0
    n_chauffes = 0
    serie_sfr = []
    m_gaz0 = float(m[kind == 3].sum())

    for pas in range(n_pas):
        t_ma = (pas + 1) * dt_ma
        # Demi-pas gravité
        vel += 0.5 * dt * acc_grav

        # Avance non-gaz
        est_gaz = kind == 3
        qui = np.where(est_gaz)[0]
        pos[~est_gaz] += dt * vel[~est_gaz]

        # Sous-pas SPH sur le gaz
        if len(qui) >= 32:
            p, v, mm, uu, hh, rr = pos[qui], vel[qui], m[qui], u[qui], h[qui], rho[qui]
            if len(acc_sph) != len(qui):
                r_init = gcpu.sph(p, v, mm, hh, u=uu, gamma=gp.GAMMA, h_min=H_MIN, h_max=H_MAX, passes=2, energie='monaghan')
                acc_sph, du_sph = r_init['acc'], r_init['dudt']
                hh, rr = r_init['h'], r_init['rho']
                taux = float((r_init['vsig'] / r_init['h']).max())
            k_sub = 1
            while k_sub < 64 and (dt / k_sub) * taux > COURANT:
                k_sub *= 2
            d = dt / k_sub
            pire = 0.0
            for _ in range(k_sub):
                v += 0.5 * d * acc_sph
                uu_avant = uu + 0.5 * d * du_sph
                if avec_refroidissement:
                    uu = plancher_u(uu_avant, rr, avec_eos=avec_eos)
                    e_plancher_erg += float(np.sum(mm * (uu - uu_avant))) * ERG_PAR_MU
                else:
                    uu = np.maximum(uu_avant, 1e-6)
                p += d * v
                u_pred = np.maximum(uu + 0.5 * d * du_sph, U_PLANCHER if avec_refroidissement else 1e-6)
                rs = gcpu.sph(p, v + 0.5 * d * acc_sph, mm, hh, u=u_pred,
                              gamma=gp.GAMMA, h_min=H_MIN, h_max=H_MAX, passes=2, energie='monaghan')
                hh, rr = rs['h'], rs['rho']
                acc_sph, du_sph = rs['acc'], rs['dudt']
                v += 0.5 * d * acc_sph
                uu_avant = uu + 0.5 * d * du_sph
                if avec_refroidissement:
                    uu = plancher_u(uu_avant, rr, avec_eos=avec_eos)
                    e_plancher_erg += float(np.sum(mm * (uu - uu_avant))) * ERG_PAR_MU
                    uu2 = refroid.refroidir(uu, rr, d, xp=np)
                    e_ray_erg += float(np.sum(mm * (uu - uu2))) * ERG_PAR_MU
                    uu_ap = plancher_u(uu2, rr, avec_eos=avec_eos)
                    e_plancher_erg += float(np.sum(mm * (uu_ap - uu2))) * ERG_PAR_MU
                    uu = uu_ap
                else:
                    uu = np.maximum(uu_avant, 1e-6)
                pire = max(pire, float((rs['vsig'] / rs['h']).max()))
            pos[qui], vel[qui], u[qui], h[qui], rho[qui] = p, v, uu, hh, rr
            taux = pire

        # Gravité à la fin du pas + second demi-pas gravité
        acc_grav, phi = gravite_directe(pos, m, eps)
        vel += 0.5 * dt * acc_grav

        # Naissance d'étoiles (loi de Schmidt, mêmes seuils SEUIL_NH = 0,1 et EFFICACITE = 0,01)
        n_nees = 0
        if avec_sf and len(qui) > 0:
            dense = (rho[qui] * NH_PAR_MSOL_KPC3) > SEUIL_NH
            t_ff = np.sqrt(3.0 * math.pi / (32.0 * G * np.maximum(rho[qui], 1e-30)))
            proba = np.where(dense, 1.0 - np.exp(-EFFICACITE * dt / t_ff), 0.0)
            nee = rng.random(len(qui)) < proba
            n_nees = int(nee.sum())
            if n_nees:
                idx_n = qui[nee]
                kind[idx_n] = 5
                naissance_ma[idx_n] = t_ma
                acc_sph = np.empty((0, 3))

        # Rétroaction SN (Dalla Vecchia & Schaye 2012, réserve exacte)
        if avec_sn:
            et = np.where(kind == 5)[0]
            gaz_i = np.where(kind == 3)[0]
            if len(et) > 0 and len(gaz_i) >= 16:
                age_ans = np.maximum((t_ma - naissance_ma[et]) * 1e6, 0.0)
                pas_ans = dt_ma * 1e6
                dE = m[et] * explo.energie_liberee(np.maximum(age_ans - pas_ans, 0.0), pas_ans, xp=np)
                reserve[et] += dE
                e_sn_lib_erg += float(dE.sum())
                q = gp.energie_quantum(float(np.median(m[gaz_i])))
                nc = gp.nombre_de_chauffes(reserve[et], q, rng, xp=np)
                act = np.where(nc > 0)[0]
                if len(act) > 0:
                    arbre = cKDTree(pos[gaz_i])
                    _, vois = arbre.query(pos[et[act]], k=16)
                    if vois.ndim == 1:
                        vois = vois[None, :]
                    mg_loc = m[gaz_i].copy(); ug_loc = u[gaz_i].copy(); res_loc = reserve[et[act]].copy()
                    c_ch, dep = gp.deposer(res_loc, nc[act], vois, mg_loc, ug_loc, rng)
                    u[gaz_i] = ug_loc; reserve[et[act]] = res_loc
                    e_sn_dep_erg += dep; n_chauffes += c_ch
                    acc_sph = np.empty((0, 3))

        if (pas + 1) % max(1, int(round(10.0 / dt_ma))) == 0 or pas == n_pas - 1:
            m_et = float(m[kind == 5].sum())
            serie_sfr.append(dict(t_ma=round(t_ma, 2), n_etoiles=int((kind == 5).sum()),
                                  m_etoiles_msol=m_et, frac_convertie=m_et / m_gaz0,
                                  sfr_moy_msol_an=m_et / (t_ma * 1e6)))

    ek1, ep1, eg1 = energie_totale()
    e1 = ek1 + ep1 + eg1
    g_fin = kind == 3
    T_fin = u[g_fin] * gp.K_PAR_U
    m_et_fin = float(m[kind == 5].sum())
    return dict(
        duree_ma=duree_ma, dt_ma=dt_ma, wall_s=round(time.time() - t0_wall, 2),
        avec_refroidissement=avec_refroidissement, avec_sf=avec_sf, avec_sn=avec_sn, avec_eos=avec_eos,
        m_gaz_init_msol=m_gaz0,
        m_gaz_fin_msol=float(m[g_fin].sum()),
        m_etoiles_fin_msol=m_et_fin,
        n_etoiles_fin=int((kind == 5).sum()),
        frac_convertie=m_et_fin / m_gaz0,
        sfr_moy_msol_an=m_et_fin / (duree_ma * 1e6),
        T_med_fin_K=float(np.median(T_fin)) if len(T_fin) else 0.0,
        T_q25_fin_K=float(np.percentile(T_fin, 25)) if len(T_fin) else 0.0,
        T_q75_fin_K=float(np.percentile(T_fin, 75)) if len(T_fin) else 0.0,
        frac_chaud_1e5=float((T_fin > 1e5).mean()) if len(T_fin) else 0.0,
        energie_init=dict(ek=ek0, ep=ep0, eg=eg0, tot=e0),
        energie_fin=dict(ek=ek1, ep=ep1, eg=eg1, tot=e1),
        delta_e_rel=float((e1 - e0) / abs(e0)) if abs(e0) > 0 else 0.0,
        e_rayonnee_erg=e_ray_erg,
        e_plancher_erg=e_plancher_erg,
        e_sn_liberee_erg=e_sn_lib_erg,
        e_sn_deposee_erg=e_sn_dep_erg,
        e_sn_reserve_erg=float(reserve.sum()),
        n_chauffes_sn=int(n_chauffes),
        profils=profils_radiaux(pos[g_fin], vel[g_fin], m[g_fin], rho[g_fin], T_fin),
        serie_sfr=serie_sfr,
    )


def analyser_gizmo(gizmo_npz: dict) -> dict:
    """Extrait les mêmes métriques sur les instantanés GIZMO (MFM + COOLING + GALSF)."""
    n_snaps = int(gizmo_npz['n_snaps'])
    last = n_snaps - 1
    m_gaz0 = float(gizmo_npz['m_g_0'].sum())
    serie_sfr = []
    for k in range(n_snaps):
        t_ma = float(gizmo_npz[f't_ma_{k}'])
        m_s = float(gizmo_npz[f'm_s_{k}'].sum())
        if t_ma > 0:
            serie_sfr.append(dict(t_ma=round(t_ma, 2), n_etoiles=int(len(gizmo_npz[f'm_s_{k}'])),
                                  m_etoiles_msol=m_s, frac_convertie=m_s / m_gaz0,
                                  sfr_moy_msol_an=m_s / (t_ma * 1e6)))

    pos_g = gizmo_npz[f'pos_g_{last}']; vel_g = gizmo_npz[f'vel_g_{last}']
    m_g = gizmo_npz[f'm_g_{last}']; u_g = gizmo_npz[f'u_g_{last}']; rho_g = gizmo_npz[f'rho_g_{last}']
    ne_g = gizmo_npz[f'ne_g_{last}'] if f'ne_g_{last}' in gizmo_npz else None
    T_g = temperature_gizmo_k(u_g, ne_g)
    m_s_fin = float(gizmo_npz[f'm_s_{last}'].sum())
    t_fin = float(gizmo_npz[f't_ma_{last}'])

    # Énergies mécanique + interne à t=0 et t=t_fin (même gravité directe pour comparaison cohérente)
    def e_snap(k):
        pg, vg, mg, ug = gizmo_npz[f'pos_g_{k}'], gizmo_npz[f'vel_g_{k}'], gizmo_npz[f'm_g_{k}'], gizmo_npz[f'u_g_{k}']
        ph, vh, mh = gizmo_npz[f'pos_h_{k}'], gizmo_npz[f'vel_h_{k}'], gizmo_npz[f'm_h_{k}']
        ps, vs, ms = gizmo_npz[f'pos_s_{k}'], gizmo_npz[f'vel_s_{k}'], gizmo_npz[f'm_s_{k}']
        pos_all = np.vstack([pg, ph, ps]) if len(ps) else np.vstack([pg, ph])
        vel_all = np.vstack([vg, vh, vs]) if len(ps) else np.vstack([vg, vh])
        m_all = np.concatenate([mg, mh, ms]) if len(ps) else np.concatenate([mg, mh])
        eps_all = np.concatenate([np.full(len(mg), EPS_GAZ), np.full(len(mh), EPS_HALO), np.full(len(ms), EPS_GAZ)])
        _, phi = gravite_directe(pos_all, m_all, eps_all)
        ek = 0.5 * float(np.sum(m_all * np.sum(vel_all * vel_all, axis=1)))
        ep = 0.5 * float(np.sum(m_all * phi))
        eg = float(np.sum(mg * ug))
        return dict(ek=ek, ep=ep, eg=eg, tot=ek + ep + eg)

    e0 = e_snap(0)
    e1 = e_snap(last)
    return dict(
        duree_ma=round(t_fin, 2),
        wall_s=float(gizmo_npz['wall_s']),
        m_gaz_init_msol=m_gaz0,
        m_gaz_fin_msol=float(m_g.sum()),
        m_etoiles_fin_msol=m_s_fin,
        n_etoiles_fin=int(len(gizmo_npz[f'm_s_{last}'])),
        frac_convertie=m_s_fin / m_gaz0,
        sfr_moy_msol_an=m_s_fin / (t_fin * 1e6) if t_fin > 0 else 0.0,
        T_med_fin_K=float(np.median(T_g)) if len(T_g) else 0.0,
        T_q25_fin_K=float(np.percentile(T_g, 25)) if len(T_g) else 0.0,
        T_q75_fin_K=float(np.percentile(T_g, 75)) if len(T_g) else 0.0,
        frac_chaud_1e5=float((T_g > 1e5).mean()) if len(T_g) else 0.0,
        energie_init=e0,
        energie_fin=e1,
        delta_e_rel=float((e1['tot'] - e0['tot']) / abs(e0['tot'])) if abs(e0['tot']) > 0 else 0.0,
        profils=profils_radiaux(pos_g, vel_g, m_g, rho_g, T_g),
        serie_sfr=serie_sfr,
    )


def comparer_resultats(gizmo: dict, gt_sans_sn: dict, gt_avec_sn: dict, adiab: dict) -> dict:
    """Calcule les écarts quantitatifs synthétiques entre GIZMO et GazThermique."""
    ecarts_anneaux = []
    for pg, pt in zip(gizmo['profils'], gt_sans_sn['profils']):
        if pg['n'] == 0 or pt['n'] == 0:
            continue
        ecarts_anneaux.append(dict(
            r=pg['r'],
            ratio_sigma=round(pt['sigma_msol_kpc2'] / max(pg['sigma_msol_kpc2'], 1e-30), 3),
            ratio_nh=round(pt['nh_med'] / max(pg['nh_med'], 1e-30), 3),
            ratio_T=round(pt['T_med'] / max(pg['T_med'], 1e-30), 3),
            gizmo_T_med=round(pg['T_med'], 0),
            gt_T_med=round(pt['T_med'], 0),
            gizmo_nh_med=round(pg['nh_med'], 3),
            gt_nh_med=round(pt['nh_med'], 3),
        ))
    ratio_sfr_sans_sn = gt_sans_sn['m_etoiles_fin_msol'] / max(gizmo['m_etoiles_fin_msol'], 1.0)
    ratio_sfr_avec_sn = gt_avec_sn['m_etoiles_fin_msol'] / max(gizmo['m_etoiles_fin_msol'], 1.0)
    return dict(
        ratio_masse_etoiles_sans_sn_vs_gizmo=round(ratio_sfr_sans_sn, 3),
        ratio_masse_etoiles_avec_sn_vs_gizmo=round(ratio_sfr_avec_sn, 3),
        conservation_energie_adiabatique_rel=adiab['delta_e_rel'],
        ecarts_anneaux_sans_sn_vs_gizmo=ecarts_anneaux,
    )


def main() -> None:
    banc = sys.argv[1] if len(sys.argv) > 1 else r'C:\tmp\natif\arbitrage-gaz'
    sortie = sys.argv[2] if len(sys.argv) > 2 else os.path.join(banc, 'comparaison_gizmo_gaz.json')
    ic = dict(np.load(os.path.join(banc, 'disque_arbitrage_ics.npz')))
    gz = dict(np.load(os.path.join(banc, 'gizmo_resultats.npz')))

    print('=== [1/4] Analyse des instantanés GIZMO (MFM + COOLING + GALSF) ===', flush=True)
    res_gizmo = analyser_gizmo(gz)
    print(f"  GIZMO ({res_gizmo['duree_ma']} Ma, {res_gizmo['wall_s']} s) : M* = {res_gizmo['m_etoiles_fin_msol']:.3e} M☉ "
          f"({100 * res_gizmo['frac_convertie']:.2f} %), SFR = {res_gizmo['sfr_moy_msol_an']:.2f} M☉/an, "
          f"T_med = {res_gizmo['T_med_fin_K']:.0f} K", flush=True)

    print('=== [2/4] GazThermique CPU SANS rétroaction SN (0 -> 50 Ma) ===', flush=True)
    res_gt_sans = simuler_gaz_thermique(ic, duree_ma=50.0, dt_ma=1.0, avec_refroidissement=True, avec_sf=True, avec_sn=False)
    print(f"  GazThermique sans SN ({res_gt_sans['wall_s']} s) : M* = {res_gt_sans['m_etoiles_fin_msol']:.3e} M☉ "
          f"({100 * res_gt_sans['frac_convertie']:.2f} %), SFR = {res_gt_sans['sfr_moy_msol_an']:.2f} M☉/an, "
          f"T_med = {res_gt_sans['T_med_fin_K']:.0f} K", flush=True)

    print('=== [3/4] GazThermique CPU AVEC rétroaction SN Dalla Vecchia & Schaye (0 -> 50 Ma) ===', flush=True)
    res_gt_avec = simuler_gaz_thermique(ic, duree_ma=50.0, dt_ma=1.0, avec_refroidissement=True, avec_sf=True, avec_sn=True)
    print(f"  GazThermique avec SN ({res_gt_avec['wall_s']} s) : M* = {res_gt_avec['m_etoiles_fin_msol']:.3e} M☉ "
          f"({100 * res_gt_avec['frac_convertie']:.2f} %), SFR = {res_gt_avec['sfr_moy_msol_an']:.2f} M☉/an, "
          f"T_med = {res_gt_avec['T_med_fin_K']:.0f} K, chauffes SN = {res_gt_avec['n_chauffes_sn']}, "
          f"gaz > 1e5 K = {100 * res_gt_avec['frac_chaud_1e5']:.1f} %", flush=True)

    print('=== [4/4] Contrôle adiabatique pur GazThermique Monaghan (0 -> 20 Ma, sans refroidissement ni SF) ===', flush=True)
    res_adiab = simuler_gaz_thermique(ic, duree_ma=20.0, dt_ma=1.0, avec_refroidissement=False, avec_sf=False, avec_sn=False, avec_eos=False)
    print(f"  Adiabatique Monaghan ({res_adiab['wall_s']} s) : ΔE/E0 = {res_adiab['delta_e_rel']:+.3e}", flush=True)

    synthese = comparer_resultats(res_gizmo, res_gt_sans, res_gt_avec, res_adiab)
    rapport = dict(gizmo=res_gizmo, gaz_thermique_sans_sn=res_gt_sans,
                   gaz_thermique_avec_sn=res_gt_avec, controle_adiabatique=res_adiab, synthese=synthese)
    os.makedirs(os.path.dirname(os.path.abspath(sortie)), exist_ok=True)
    with open(sortie, 'w', encoding='utf-8') as f:
        json.dump(rapport, f, ensure_ascii=False, indent=2)
    print(f'Rapport JSON écrit -> {sortie}', flush=True)


if __name__ == '__main__':
    main()
