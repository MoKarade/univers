#!/usr/bin/env python3
"""Fiches détaillées des trous noirs stellaires de l'appli PC -> donnees/pc/fiches/trous_noirs.tsv.

Génère uniquement les valeurs vérifiées dans les articles de référence (Gaia BH1, Gaia BH2, Gaia BH3, Cygnus X-1)
et les grandeurs calculées par relativité générale (rayon de Schwarzschild r_s = 2 G M / c²).
Usage : python pipeline/natif/fiches_trous_noirs.py [chemin_sortie]
"""
import os
import sys

K_GM_SUN_C2_M = 1476.6250  # IAU 2015 B3 : G M_sun / c^2 (m)
K_PC_LY = 3.2615637769

STELLAR_HOLES = [
    {
        "name": "Gaia BH1",
        "kind": "trou noir stellaire",
        "gaia_id": "Gaia DR3 4373465352415301632",
        "ra_deg": "262.17125",
        "dec_deg": "-0.58097",
        "dist_pc": 478.0,
        "dist_err": "5.0",
        "mass": 9.62,
        "mass_str": "9.62",
        "mass_err": "0.18",
        "method": "orbite astrométrique (Gaia DR3)",
        "source": "El-Badry et al. 2023 (MNRAS 518, 1057) ; coordonnées ICRS SIMBAD",
    },
    {
        "name": "Gaia BH2",
        "kind": "trou noir stellaire",
        "gaia_id": "Gaia DR3 5870569352746779008",
        "ra_deg": "207.56978",
        "dec_deg": "-59.23898",
        "dist_pc": 1160.0,
        "dist_err": "20.0",
        "mass": 8.94,
        "mass_str": "8.94",
        "mass_err": "0.34",
        "method": "orbite astrométrique (Gaia DR3)",
        "source": "El-Badry et al. 2023 (MNRAS 521, 4323) ; coordonnées ICRS SIMBAD",
    },
    {
        "name": "Gaia BH3",
        "kind": "trou noir stellaire",
        "gaia_id": "Gaia DR3 4318465066420528000",
        "ra_deg": "294.82797",
        "dec_deg": "14.93167",
        "dist_pc": 590.6,
        "dist_err": "5.8",
        "mass": 32.70,
        "mass_str": "32.70",
        "mass_err": "0.82",
        "method": "orbite astrométrique (Gaia DR3)",
        "source": "Gaia Collaboration, Panuzzo et al. 2024 (A&A 686, L2) ; coordonnées ICRS SIMBAD",
    },
    {
        "name": "Cygnus X-1",
        "kind": "trou noir stellaire",
        "gaia_id": "HDE 226868",
        "ra_deg": "299.59031",
        "dec_deg": "35.20161",
        "dist_pc": 2220.0,
        "dist_err": "+180/-170",
        "mass": 21.2,
        "mass_str": "21.2",
        "mass_err": "2.2",
        "method": "parallaxe radio VLBA et modélisation du système binaire",
        "source": "Miller-Jones et al. 2021 (Science 371, 1046) ; coordonnées ICRS SIMBAD",
    },
]


def build_rows():
    lines = [
        "# fiches_trous_noirs.py : trous noirs stellaires mesurés (Gaia BH1-BH3, Cygnus X-1)",
        "# cle\tgroupe\tlibelle\tvaleur\tincertitude\tunite\tstatut\tsource",
    ]
    for h in STELLAR_HOLES:
        k = h["name"]
        src = h["source"]
        dist_ly = h["dist_pc"] * K_PC_LY
        rs_km = 2.0 * h["mass"] * K_GM_SUN_C2_M / 1000.0
        rows = [
            ("Identité", "Type d'astre", h["kind"], "", "", "publié", src),
            ("Identité", "Identifiant catalogue", h["gaia_id"], "", "", "publié", src),
            ("Position", "Ascension droite (ICRS J2000)", h["ra_deg"], "", "°", "mesuré", src),
            ("Position", "Déclinaison (ICRS J2000)", h["dec_deg"], "", "°", "mesuré", src),
            ("Position", "Distance", f"{h['dist_pc']:.1f}".rstrip("0").rstrip("."), h["dist_err"], "pc", "mesuré", src),
            ("Position", "Distance (en années-lumière)", f"{dist_ly:.1f}", "", "al", "calculé", f"{src} ; 1 pc = {K_PC_LY} al"),
            ("Physique", "Masse", h["mass_str"], h["mass_err"], "masses solaires", "mesuré", src),
            ("Physique", "Rayon de Schwarzschild (2 G M / c²)", f"{rs_km:.2f}", "", "km", "calculé", "relativité générale (trou noir sans rotation)"),
            ("Physique", "Méthode de mesure", h["method"], "", "", "publié", src),
        ]
        for grp, lbl, val, err, unit, st, s in rows:
            lines.append(f"{k}\t{grp}\t{lbl}\t{val}\t{err}\t{unit}\t{st}\t{s}")
    return "\n".join(lines) + "\n"


def main():
    root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
    out_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "donnees", "pc", "fiches", "trous_noirs.tsv")
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(build_rows())
    print(f"Ecrit : {out_path}")


if __name__ == "__main__":
    main()
