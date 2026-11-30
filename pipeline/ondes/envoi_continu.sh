#!/bin/bash
# Envoie les paquets déjà finis du relevé en cours dès que le transitoire local dépasse 25 Go (les paquets d'un morceau
# fini ne changent plus ; les .part en cours d'écriture sont ignorés par envoi_tuiles.py).
ICI="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$ICI/../.." && pwd)"
DATA="${UNIVERS_ONDES_DATA:-$REPO/donnees/ondes}"
mkdir -p "$DATA/logs"
cd "$DATA" || exit 1
PY="$LOCALAPPDATA/univers-gpu-venv/Scripts/python.exe"
while true; do
  s=$(du -sm tuiles_paquets brut 2>/dev/null | awk '{t+=$1} END{print t+0}')
  if [ "$s" -gt 25000 ] && [ -d tuiles_paquets ]; then
    for n in $(ls tuiles_paquets); do
      if find "tuiles_paquets/$n" -name 'p*.bin' | grep -q .; then
        echo "$(date +%H:%M) transitoire ${s} Mo : envoi intermédiaire de $n"
        "$PY" -I "$ICI/envoi_tuiles.py" "$n" >> logs/envoi_tuiles.log 2>&1 && echo "$(tail -1 logs/envoi_tuiles.log)" || echo "ÉCHEC envoi intermédiaire $n"
      fi
    done
  fi
  sleep 120
done
