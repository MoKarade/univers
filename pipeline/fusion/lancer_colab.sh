#!/usr/bin/env bash
# Lanceur Linux (Google Colab, WSL2, serveur GPU) pour le grand calcul du Groupe local (20 M / 50 M).
#
# Modes pris en charge :
#   1. Reprise légère automatique d'un film v3 déjà commencé (si $S/film/reprise.npz et $S/film/film.json existent) :
#      aucun besoin de UNIVERS_DONNEES, UNIVERS_GALAXIES ni UNIVERS_ETAT ; il suffit du code, de la marée et de $S/film/.
#   2. Chaîne complète : passe (-1 Ga -> aujourd'hui), calage de barre, étoiles visibles, puis futur (0 -> +10 Ga).
#
# Variables principales :
#   UNIVERS_PYTHON          : exécutable Python avec cupy, numpy, scipy (défaut : python3)
#   UNIVERS_GAZ             : 0 (sans gaz), 1 (gaz isotherme tiède), 2 (GazThermique complet) — défaut : 1
#   UNIVERS_EFFICACITE      : efficacité de formation d'étoiles (ex. 0.0115)
#   UNIVERS_MAREE           : chemin vers maree_ciel_reel.csv (défaut : ../../pipeline/contraint/tables_raccord/ciel_reel/maree_ciel_reel.csv)
#   UNIVERS_FILM            : 3 (défaut) ou 2
#   UNIVERS_FIN_GA          : horizon futur en Ga (défaut : 10.0)
#   UNIVERS_SAUVEGARDE_MA   : fréquence de sauvegarde de reprise en Ma (défaut : 14 pour résister aux coupures Colab 12h/24h)
#   UNIVERS_PAS_MA          : pas de gravité de base en Ma (optionnel, défaut 0.25 dans rencontre.py)
#   UNIVERS_PAS_RENCONTRE_MA: pas réduit pendant les rencontres (ex. 0.0625)
#   UNIVERS_RENCONTRES      : seuils de paires (optionnel)
#   UNIVERS_DONNEES         : dossier contenant gaia/ et donnees/ (requis uniquement hors reprise légère)
#   UNIVERS_GALAXIES        : dossier des 5 galaxies de départ AGAMA (requis uniquement hors reprise légère)
#   UNIVERS_ETAT            : fichier etat_corrige.json (requis uniquement hors reprise légère)
#
# Usage : bash pipeline/fusion/lancer_colab.sh <dossier_sortie>
set -u

ICI="$(cd "$(dirname "$0")" && pwd)"
RACINE="$(cd "$ICI/../.." && pwd)"
PY="${UNIVERS_PYTHON:-python3}"
S="${1:?Usage : bash lancer_colab.sh <dossier_sortie>}"

export PYTHONIOENCODING=utf-8
mkdir -p "$S"
cd "$ICI" || exit 1

VERROU="$S/lanceur.pid"
if [ -f "$VERROU" ] && kill -0 "$(cat "$VERROU")" 2>/dev/null; then
  echo "déjà en cours (processus $(cat "$VERROU"))"
  exit 0
fi
echo $$ > "$VERROU"
trap 'rm -f "$VERROU"' EXIT

# Validation du mode gaz (0, 1 ou 2)
GAZ_MODE="${UNIVERS_GAZ:-1}"
case "$GAZ_MODE" in
  0|1|2) ;;
  *)
    echo "ERREUR : UNIVERS_GAZ doit valoir 0, 1 (tiède) ou 2 (GazThermique), reçu '$GAZ_MODE'" | tee -a "$S/journal.txt"
    exit 2
    ;;
esac

MAREE_DEFAUT="$RACINE/pipeline/contraint/tables_raccord/ciel_reel/maree_ciel_reel.csv"
MAREE_EFF="${UNIVERS_MAREE:-$MAREE_DEFAUT}"

GAZ=""
[ "$GAZ_MODE" != "0" ] && GAZ="--gaz=$GAZ_MODE"
[ -n "$MAREE_EFF" ] && [ -f "$MAREE_EFF" ] && GAZ="$GAZ --maree=$MAREE_EFF"
[ -n "${UNIVERS_EFFICACITE:-}" ] && GAZ="$GAZ --efficacite=$UNIVERS_EFFICACITE"
[ -n "${UNIVERS_PAS_MA:-}" ] && GAZ="$GAZ --pas-ma=$UNIVERS_PAS_MA"
[ -n "${UNIVERS_PAS_RENCONTRE_MA:-}" ] && GAZ="$GAZ --pas-rencontre-ma=$UNIVERS_PAS_RENCONTRE_MA"
[ -n "${UNIVERS_RENCONTRES:-}" ] && GAZ="$GAZ --rencontres=$UNIVERS_RENCONTRES"

FILM_VER="${UNIVERS_FILM:-3}"
FIN_GA="${UNIVERS_FIN_GA:-10.0}"
SAUVEGARDE_MA="${UNIVERS_SAUVEGARDE_MA:-14}"
CENTRAUX="${UNIVERS_CENTRAUX:-740000,870000,2100000}"

# ---------------------------------------------------------------------------
# 1. Reprise légère automatique d'un film v3 déjà commencé (Drive / Colab)
# ---------------------------------------------------------------------------
if [ -f "$S/film/reprise.npz" ] && [ -f "$S/film/film.json" ] && [ "$FILM_VER" = "3" ]; then
  echo "=== reprise légère du film v3 (gaz=$GAZ_MODE, sauvegarde=${SAUVEGARDE_MA} Ma, $(date '+%d/%m %H:%M')) ===" >> "$S/journal.txt"
  "$PY" -u rencontre.py futur "$S" "$FIN_GA" $GAZ \
    --releve-ma=10 --champ=2 --film=3 --centraux="$CENTRAUX" \
    --sauvegarde-ma="$SAUVEGARDE_MA" >> "$S/journal.txt" 2>&1
  code=$?
  echo "=== fin ($(date '+%d/%m %H:%M')), code $code ===" >> "$S/journal.txt"
  exit $code
fi

# ---------------------------------------------------------------------------
# 2. Chaîne complète (passe -> barre -> étoiles visibles -> futur)
# ---------------------------------------------------------------------------
D="${UNIVERS_DONNEES:?dossier des données (gaia/, donnees/) requis hors reprise : UNIVERS_DONNEES}"
GAL="${UNIVERS_GALAXIES:?dossier des cinq galaxies de départ requis hors reprise : UNIVERS_GALAXIES}"
ETAT="${UNIVERS_ETAT:?état de départ (etat_corrige.json) requis hors reprise : UNIVERS_ETAT}"
TR="${UNIVERS_TRACEURS:-$D/donnees/etoiles-visibles}"

if [ ! -f "$S/aujourdhui.npz" ]; then
  echo "=== passe : d'il y a 1 Ga à aujourd'hui (gaz=$GAZ_MODE, $(date '+%d/%m %H:%M')) ===" >> "$S/journal.txt"
  if [ ! -f "$S/angles.txt" ]; then
    if [ ! -f "$S/passage1.npz" ]; then
      "$PY" -u rencontre.py passe "$GAL" "$S" --etat="$ETAT" $GAZ --releve-ma=50 >> "$S/journal.txt" 2>&1 || { echo "ECHEC du passe" >> "$S/journal.txt"; exit 1; }
      mv "$S/aujourdhui.npz" "$S/passage1.npz"
    fi
    cp "$S/passage1.npz" "$S/aujourdhui.npz"
    "$PY" -u rencontre.py barre "$S" --traceurs="$TR" >> "$S/journal.txt" 2>&1 || { echo "ECHEC de la mesure de la barre" >> "$S/journal.txt"; exit 1; }
    rm -f "$S/aujourdhui.npz" "$S/reprise.npz"
    "$PY" -c "import json,sys; b=json.load(open(sys.argv[1]+'/barre.json',encoding='utf-8')); print(','.join(f\"{n}:{v['tourner_de']}\" for n,v in b.items()))" "$S" > "$S/angles.txt"
    mv "$S/barre.json" "$S/barre_passage1.json"
  fi
  echo "=== passe avec la barre calée : $(cat "$S/angles.txt") ($(date '+%d/%m %H:%M')) ===" >> "$S/journal.txt"
  "$PY" -u rencontre.py passe "$GAL" "$S" --etat="$ETAT" $GAZ --releve-ma=50 --angles="$(cat "$S/angles.txt")" >> "$S/journal.txt" 2>&1 || { echo "ECHEC du passe" >> "$S/journal.txt"; exit 1; }
  "$PY" -u rencontre.py barre "$S" --traceurs="$TR" >> "$S/journal.txt" 2>&1
  [ -f "$S/tour.json" ] || "$PY" -u rencontre.py tourner "$S" --traceurs="$TR" >> "$S/journal.txt" 2>&1 || echo "tour d'Andromède raté : barre laissée telle quelle" >> "$S/journal.txt"
fi

# Contrôle d'arrivée des quatre voisines avant de lancer le futur
"$PY" - "$S" >> "$S/journal.txt" 2>&1 <<'EOF' || { echo "ARRÊT : arrivée trop loin des mesures, le futur n'est pas lancé" >> "$S/journal.txt"; exit 2; }
import json, sys
e = json.load(open(sys.argv[1] + '/etat_corrige.json', encoding='utf-8'))['ecart_du_tir']
limites = dict(andromede=10, triangle=10, grand_nuage=12, petit_nuage=25)      # kpc
ok = all(e[n]['distance_kpc'] <= limites[n] for n in limites)
print('arrivée :', {n: (e[n]['distance_kpc'], e[n]['vitesse_kms']) for n in limites}, '->', 'bonne' if ok else 'TROP LOIN')
sys.exit(0 if ok else 1)
EOF

if [ -n "${UNIVERS_CONTRAT:-}" ]; then
  if [ ! -f "$S/aujourdhui_brut.npz" ]; then
    "$PY" -u caler_plan.py "$S" >> "$S/journal.txt" 2>&1 || { echo "ECHEC du calage du plan" >> "$S/journal.txt"; exit 1; }
  fi
  if [ ! -f "$S/etoiles/vl_etoiles.bin" ]; then
    mkdir -p "$S/etoiles"
    "$PY" ../natif/etoiles_visibles_masse.py "$UNIVERS_CONTRAT" "$S/aujourdhui.npz" "$D/gaia/gaia.bin,$D/gaia/gaia_b.bin" "$D/donnees/etoiles.bin" "$D/gaia/gaia_agrege.bin" "$S/etoiles" >> "$S/journal.txt" 2>&1 || { echo "ECHEC des étoiles visibles" >> "$S/journal.txt"; exit 1; }
    if [ -n "${UNIVERS_CONTRATS_VOISINES:-}" ]; then
      "$PY" ../natif/etoiles_visibles_voisines_masse.py "$UNIVERS_CONTRATS_VOISINES" "$S/aujourdhui.npz" "$GAL" "$S/etoiles" >> "$S/journal.txt" 2>&1 || { echo "ECHEC des étoiles visibles des voisines" >> "$S/journal.txt"; exit 1; }
    else
      for n in andromede triangle grand_nuage petit_nuage; do cp "$TR/etoiles_visibles_$n.npz" "$S/etoiles/"; done
    fi
  fi
  TR="$S/etoiles"
fi

echo "=== futur : d'aujourd'hui à +${FIN_GA} Ga (gaz=$GAZ_MODE, sauvegarde=${SAUVEGARDE_MA} Ma, $(date '+%d/%m %H:%M')) ===" >> "$S/journal.txt"
FILM=""
if [ "$FILM_VER" = "3" ]; then
  FILM="--film=3 --centraux=$CENTRAUX --sauvegarde-ma=$SAUVEGARDE_MA"
  [ -n "${UNIVERS_GAIA:-}" ] && FILM="$FILM --gaia=$UNIVERS_GAIA"
  [ -n "${UNIVERS_NAINES:-}" ] && FILM="$FILM --naines=$UNIVERS_NAINES"
fi
"$PY" -u rencontre.py futur "$S" "$FIN_GA" $GAZ --traceurs="$TR" --releve-ma=10 --champ=2 $FILM >> "$S/journal.txt" 2>&1
code=$?
echo "=== fin ($(date '+%d/%m %H:%M')), code $code ===" >> "$S/journal.txt"
exit $code
