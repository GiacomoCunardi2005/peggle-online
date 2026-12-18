#!/usr/bin/env bash
# Peggle Online - installa la mod su Linux (Steam + Proton).
# Uso: curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/main/install.sh | bash
set -euo pipefail
RAW=${RAW:-https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/main}
CF=${CF:-https://github.com/cloudflare/cloudflared/releases/latest/download/cloudflared-windows-amd64.exe}
OFF=1855906   # il gioco vero dentro il Peggle.exe di Steam

G=${PEGGLE_DIR:-}
if [ -z "$G" ]; then
  for s in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do
    vdf="$s/steamapps/libraryfolders.vdf"; [ -f "$vdf" ] || continue
    while IFS= read -r lib; do
      [ -f "$lib/steamapps/common/Peggle Deluxe/Peggle.exe" ] && { G="$lib/steamapps/common/Peggle Deluxe"; break 2; }
    done < <(echo "$s"; grep -oP '"path"\s*"\K[^"]+' "$vdf")
  done
fi
[ -n "$G" ] && [ -f "$G/Peggle.exe" ] || { echo "Peggle Deluxe non trovato. Indica la cartella: ... | PEGGLE_DIR=\"/percorso/Peggle Deluxe\" bash"; exit 1; }
cd "$G"; echo "Cartella del gioco: $G"

is_steam_exe() { [ "$(tail -c +$((OFF + 1)) "$1" 2>/dev/null | head -c2)" = MZ ]; }
# Peggle.exe di Steam (launcher DRM, schermo nero con Proton) -> Peggle_steam.exe; il gioco vero -> PeggleGame.exe
if is_steam_exe Peggle.exe; then mv -f Peggle.exe Peggle_steam.exe; fi
is_steam_exe Peggle_steam.exe || { echo "Peggle.exe originale non riconosciuto: serve Peggle Deluxe 1.01 di Steam."; exit 1; }
tail -c +$((OFF + 1)) Peggle_steam.exe > PeggleGame.exe

[ -f bass_orig.dll ] || mv bass.dll bass_orig.dll
curl -fsSL "$RAW/bass.dll" -o bass.dll.new && mv bass.dll.new bass.dll
# Steam avvia Peggle.exe: ora e' la finestrella Ospita / Unisciti / Gioca da solo
curl -fsSL "$RAW/PeggleLauncher.exe" -o Peggle.exe.new && mv Peggle.exe.new Peggle.exe
if [ ! -f cloudflared.exe ]; then
  echo "Scarico cloudflared (tunnel Cloudflare, ~55 MB)..."
  curl -fsSL "$CF" -o cloudflared.exe.new && mv cloudflared.exe.new cloudflared.exe
fi
[ -f peggle-online.ini ] || printf '[online]\nsblocca=1\n' > peggle-online.ini

echo
echo "Fatto! Avvia Peggle da Steam: si apre una finestrella."
echo "  Chi ospita clicca 'Ospita' e da' il codice di 4 cifre all'amico."
echo "  L'amico scrive il codice e clicca 'Unisciti'."
echo "Poi entrambi: Duello -> Play a Friend -> Play Now."
echo "Per togliere la mod: Steam -> Peggle -> Proprieta' -> File installati -> Verifica integrita'."
