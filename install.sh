#!/usr/bin/env bash
# Peggle Online - installa la mod su Linux (Steam + Proton).
# Uso: curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/main/install.sh | bash -s -- host
#      ... | bash -s -- join [indirizzo.trycloudflare.com]      (senza indirizzo: lo legge dagli appunti)
#      ... | bash -s -- off
set -euo pipefail
RAW=${RAW:-https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/main}
CF=${CF:-https://github.com/cloudflare/cloudflared/releases/latest/download/cloudflared-windows-amd64.exe}
MODE=${1:-host}; ADDR=${2:-}
case $MODE in host|join|off) ;; *) echo "Modalità sconosciuta: $MODE (usa host, join o off)"; exit 1;; esac

G=${PEGGLE_DIR:-}
if [ -z "$G" ]; then
  for s in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do
    vdf="$s/steamapps/libraryfolders.vdf"; [ -f "$vdf" ] || continue
    while IFS= read -r lib; do
      [ -f "$lib/steamapps/common/Peggle Deluxe/Peggle.exe" ] && { G="$lib/steamapps/common/Peggle Deluxe"; break 2; }
    done < <(echo "$s"; grep -oP '"path"\s*"\K[^"]+' "$vdf")
  done
fi
[ -n "$G" ] && [ -f "$G/Peggle.exe" ] || { echo "Peggle Deluxe non trovato. Indica la cartella: ... | PEGGLE_DIR=\"/percorso/Peggle Deluxe\" bash -s -- $MODE"; exit 1; }
cd "$G"; echo "Cartella del gioco: $G"

# Il launcher DRM di Peggle.exe resta su schermo nero con Proton: al suo posto il gioco vero, che contiene.
if [ ! -f Peggle_steam.exe ] && [ "$(tail -c +1855907 Peggle.exe | head -c2)" = MZ ]; then
  mv Peggle.exe Peggle_steam.exe
  tail -c +1855907 Peggle_steam.exe > Peggle.exe
  echo "Peggle.exe sostituito dal gioco senza launcher (originale in Peggle_steam.exe)"
fi

[ -f bass_orig.dll ] || mv bass.dll bass_orig.dll
curl -fsSL "$RAW/bass.dll" -o bass.dll.new && mv bass.dll.new bass.dll
if [ ! -f cloudflared.exe ]; then
  echo "Scarico cloudflared (tunnel Cloudflare, ~55 MB)..."
  curl -fsSL "$CF" -o cloudflared.exe.new && mv cloudflared.exe.new cloudflared.exe
fi

printf '[online]\n; off = gioco normale, host = ospiti tu, join = ti colleghi a un amico\nmode=%s\n; join: indirizzo ...trycloudflare.com dell'"'"'amico (vuoto = lo prende dagli appunti)\naddress=%s\nport=27615\n; 1 = Duello e livelli sbloccati senza finire lo Stage 1\nsblocca=1\n' "$MODE" "$ADDR" > peggle-online.ini

echo
echo "Fatto (modalità: $MODE). Avvia Peggle da Steam."
[ "$MODE" = host ] && echo "Il titolo della finestra mostra l'indirizzo da mandare all'amico (è già negli appunti)."
[ "$MODE" = join ] && [ -z "$ADDR" ] && echo "Copia l'indirizzo ...trycloudflare.com che ti manda l'amico: il gioco lo legge dagli appunti."
echo "Poi entrambi: Duello -> Play a Friend -> Play Now."
