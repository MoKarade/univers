#!/bin/bash
# Tuiles fines, une tâche à la fois vers l'IRSA : GALEX FUV (reprise), zones de FUV, puis NUV, W1, W2, W3, W4 (ordres 4
# à 6 puis zones). Le brut de l'ordre 6 est archivé morceau par morceau sur le Drive (--archive), celui des zones à la fin.
# Chaque relevé fini envoie ses paquets sur le Drive (envoi_tuiles.py).
ICI="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$ICI/../.." && pwd)"
DATA="${UNIVERS_ONDES_DATA:-$REPO/donnees/ondes}"
PC="${UNIVERS_PC_DIR:-$REPO/donnees/pc}"
cd "$DATA" || exit 1
mkdir -p logs
PY="$LOCALAPPDATA/univers-gpu-venv/Scripts/python.exe"
T="$REPO/pipeline/natif/tuiles_bandes.py"
AV="$(cygpath -w "$PC/avancement/ondes-tuiles.txt" 2>/dev/null || echo "$PC/avancement/ondes-tuiles.txt")"
ARCH='G:\My Drive\Marc\08 · Perso & projets\Projets\univers\archives'
declare -A SRC=([galexfuv]=GALEX-GR6-FUV [galexnuv]=GALEX-GR6-NUV [wise3]=AllWISE-W1 [wise46]=AllWISE-W2 [wise12]=AllWISE-W3 [wise22]=AllWISE-W4)
declare -A ADR=([galexfuv]=https://irsa.ipac.caltech.edu/data/hips/CDS/GALEX/GR6-03-2014/AIS-FD [galexnuv]=https://irsa.ipac.caltech.edu/data/hips/CDS/GALEX/GR6-03-2014/AIS-ND [wise3]=https://irsa.ipac.caltech.edu/data/hips/CDS/AllWISE/W1 [wise46]=https://irsa.ipac.caltech.edu/data/hips/CDS/AllWISE/W2 [wise12]=https://irsa.ipac.caltech.edu/data/hips/CDS/AllWISE/W3 [wise22]=https://irsa.ipac.caltech.edu/data/hips/CDS/AllWISE/W4)
i=1
for n in galexfuv galexnuv wise3 wise46 wise12 wise22; do
  i=$((i+1))
  "$PY" -u "$T" C:/tmp/natif/donnees $n --paquets "$DATA/tuiles_paquets" --avancement "$AV" --rang $i/7 \
        --brut "$DATA/brut/${SRC[$n]}" --archive "$ARCH\\${SRC[$n]}" >> logs/tuiles_$n.log 2>&1 \
    || { echo "ÉCHEC ordres 4-6 $n"; continue; }
  echo "$n ordres 4-6 : $(grep Écrit logs/tuiles_$n.log | tail -1)"
  "$PY" -u "$T" C:/tmp/natif/donnees $n --zones --paquets "$DATA/tuiles_paquets" --brut "$DATA/brut/${SRC[$n]}-zones" > logs/zones_$n.log 2>&1 || echo "ÉCHEC zones $n"
  echo "$n zones : $(grep Écrit logs/zones_$n.log)"
  "$PY" -I "$ICI/envoi_tuiles.py" $n >> logs/envoi_tuiles.log 2>&1 && echo "$n envoyé : $(tail -1 logs/envoi_tuiles.log)" || echo "ÉCHEC envoi $n"
  "$PY" -I "$ICI/archive_drive.py" "${SRC[$n]}-zones=brut/${SRC[$n]}-zones|${ADR[$n]}|tuiles HiPS d'ordre 8 sur M31, M101, Orion et le centre galactique" >> logs/archive_zones.log 2>&1 && echo "$n brut des zones archivé" || echo "ÉCHEC archive zones $n"
done
echo FILE_FINIE
