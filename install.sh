#!/usr/bin/env bash
# Peggle Online - installa la mod su Linux (Steam + Proton).
# Uso: curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v3.6/install.sh | bash
# Tutto viene scaricato e verificato (SHA-256) prima di toccare i file del gioco.
set -euo pipefail
TAG=v3.6
BASE=${BASE:-https://github.com/GiacomoCunardi2005/peggle-online/releases/download/$TAG}
CF=${CF:-https://github.com/cloudflare/cloudflared/releases/download/2026.12.2/cloudflared-windows-amd64.exe}
SHA_STEAM=d37a37e305e468dc48fd88eeb4e1056a086881e1be14f66f3590c99a88c44d4c      # Peggle.exe 1.01 di Steam
SHA_BASSORIG=3627adef7e04dd7aa9b8e116d0afc11dcee40d0e09d573210a4f86bdc81a80b6   # bass.dll originale
SHA_GAME=fb5236ffd85fae4c66378d0367d01fed4230b9d4db73d24dff754e9919177a13       # gioco senza launcher DRM
SHA_BASS=7a0846a2a0f082337d85ee7af071eabf6728790fca017ec0e5fa5f5e1f75e516
SHA_LAUNCHER=3ba5d632ea152ee1eb05c58f263c4d5ec1e8c8bf8903c9f62d4d5db4fd8751ef
SHA_CF=6957105acaf646bd45a85f651057bde93738a7124dc41d6324f8abfe530a7264         # cloudflared 2026.12.2
OFF=1855906   # il gioco vero dentro il Peggle.exe di Steam

fail() { echo; echo "ERRORE: $*"; echo "Nessun file del gioco e' stato modificato."; exit 1; }
sha() { sha256sum "$1" 2>/dev/null | cut -d' ' -f1; }

G=${PEGGLE_DIR:-}
if [ -z "$G" ]; then
  for s in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do
    vdf="$s/steamapps/libraryfolders.vdf"; [ -f "$vdf" ] || continue
    while IFS= read -r lib; do
      if [ -f "$lib/steamapps/common/Peggle Deluxe/Peggle.exe" ]; then G="$lib/steamapps/common/Peggle Deluxe"; break 2; fi
    done < <(echo "$s"; grep -oP '"path"\s*"\K[^"]+' "$vdf")
  done
fi
if [ -z "$G" ] || [ ! -f "$G/Peggle.exe" ]; then fail "Peggle Deluxe non trovato. Indica la cartella: ... | PEGGLE_DIR=\"/percorso/Peggle Deluxe\" bash"; fi
cd "$G"; echo "Cartella del gioco: $G"

# originali di Steam: gia' messi da parte da un'installazione precedente, oppure ancora al loro posto
is_mod() { [ -f "$1" ] && LC_ALL=C grep -aq -e "peggle-online" -e "PeggleOnline" "$1"; }
KNOWN=1
if [ "$(sha Peggle_steam.exe)" = "$SHA_STEAM" ]; then STEAM_EXE=Peggle_steam.exe
elif [ "$(sha Peggle.exe)" = "$SHA_STEAM" ]; then STEAM_EXE=Peggle.exe
else
  # versione diversa dalla 1.01 (es. 1.0.2): si installa lo stesso, la mod resta spenta finche' non e' supportata
  KNOWN=0
  if [ -f Peggle_steam.exe ]; then STEAM_EXE=Peggle_steam.exe
  elif ! is_mod Peggle.exe; then STEAM_EXE=Peggle.exe
  else fail "Peggle.exe originale non trovato. Verifica i file del gioco su Steam e riprova."; fi
  echo "ATTENZIONE: versione di Peggle non riconosciuta (SHA-256 $(sha "$STEAM_EXE"))."
  echo "  Installo lo stesso; la modalita' online resta spenta finche' questa versione non e' supportata."
fi
if [ "$(sha bass_orig.dll)" = "$SHA_BASSORIG" ] || [ "$(sha bass.dll)" = "$SHA_BASSORIG" ]; then :
elif [ "$KNOWN" = 0 ] && { [ -f bass_orig.dll ] || { [ -f bass.dll ] && ! is_mod bass.dll; }; }; then :
else fail "bass.dll originale non trovata. Verifica i file del gioco su Steam e riprova."; fi

T=$(mktemp -d "$G/.peggle-online-XXXXXX"); trap 'rm -rf "$T"' EXIT
get() {   # url file sha
  echo "Scarico $2..."
  if ! curl -fsSL --retry 3 "$1" -o "$T/$2"; then fail "download di $2 non riuscito (connessione?)"; fi
  if [ "$(sha "$T/$2")" != "$3" ]; then fail "$2 scaricato non e' quello atteso"; fi
}
if [ "$KNOWN" = 0 ]; then   # il gioco vero e' il secondo eseguibile dentro quello di Steam (o il file intero, se non c'e' il DRM)
  OFF=$(LC_ALL=C grep -obUaP '\x4d\x5a\x90\x00\x03\x00\x00\x00' "$STEAM_EXE" | cut -d: -f1 | sed -n 2p)
  OFF=${OFF:-0}
fi
tail -c +$((OFF + 1)) "$STEAM_EXE" > "$T/PeggleGame.exe"
if [ "$KNOWN" = 1 ]; then [ "$(sha "$T/PeggleGame.exe")" = "$SHA_GAME" ] || fail "estrazione del gioco non riuscita"
else [ "$(head -c 2 "$T/PeggleGame.exe")" = MZ ] || fail "estrazione del gioco non riuscita"
  echo "  Gioco estratto: SHA-256 $(sha "$T/PeggleGame.exe")"; fi
get "$BASE/bass.dll" bass.dll "$SHA_BASS"
get "$BASE/PeggleLauncher.exe" PeggleLauncher.exe "$SHA_LAUNCHER"
if [ "$(sha cloudflared.exe)" != "$SHA_CF" ]; then get "$CF" cloudflared.exe "$SHA_CF"; fi

# applica: prima copia gli originali, poi sostituisci (rename nella stessa cartella)
[ -f Peggle_steam.exe ] || cp -p Peggle.exe Peggle_steam.exe
[ -f bass_orig.dll ] || cp -p bass.dll bass_orig.dll
mv -f "$T/PeggleGame.exe" PeggleGame.exe
mv -f "$T/bass.dll" bass.dll
if [ -f "$T/cloudflared.exe" ]; then mv -f "$T/cloudflared.exe" cloudflared.exe; fi
mv -f "$T/PeggleLauncher.exe" Peggle.exe       # per ultimo: Steam avvia la finestrella solo se tutto e' a posto
[ -f peggle-online.ini ] || printf '[online]\nsblocca=1\n' > peggle-online.ini

echo
echo "Fatto! Avvia Peggle da Steam: si apre una finestrella."
echo "  Chi ospita clicca 'Ospita' e da' il codice di 4 cifre all'amico."
echo "  L'amico scrive il codice e clicca 'Unisciti'."
echo "Poi entrambi: Duello -> Play a Friend -> Play Now."
echo "Per togliere la mod: Steam -> Peggle -> Proprieta' -> File installati -> Verifica integrita'."
