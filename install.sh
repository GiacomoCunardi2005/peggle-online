#!/usr/bin/env bash
# Peggle Online - installa la mod su Linux (Steam + Proton).
# Uso: curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.0/install.sh | bash
# Tutto viene scaricato e verificato (SHA-256) prima di toccare i file del gioco.
set -euo pipefail
TAG=v4.0
BASE=${BASE:-https://github.com/GiacomoCunardi2005/peggle-online/releases/download/$TAG}
CF=${CF:-https://github.com/cloudflare/cloudflared/releases/download/2026.12.2/cloudflared-windows-amd64.exe}
SHA_STEAM=d37a37e305e468dc48fd88eeb4e1056a086881e1be14f66f3590c99a88c44d4c      # Peggle.exe 1.01 di Steam
SHA_EXE_102=5cb305a61506065978b4befd619662523cb1a934c9bcbcfcf51c7042241122fa    # Peggle.exe 1.0.2
SHA_GAME_102=020c9c6a64cd3dc3b5106a8cd503100313089dbc77e28022139683c7065d9bc3   # gioco estratto 1.0.2
SHA_BASSORIG=3627adef7e04dd7aa9b8e116d0afc11dcee40d0e09d573210a4f86bdc81a80b6   # bass.dll originale
SHA_GAME=fb5236ffd85fae4c66378d0367d01fed4230b9d4db73d24dff754e9919177a13       # gioco senza launcher DRM
SHA_BASS=0a12ba7261d1884d5ea92651d17e67fb4c41a3c97efce0909719c2cafb9f2c36
SHA_LAUNCHER=36d7789b31e4cbc3aba0bc69a0a965b0f5d21d31a92f85745ccc351d548c5b73
SHA_DDRAW=85e0f7d530dfda134793a57cb3e76b0287dcc96892ee57162dd68f47283b03a9   # cnc-ddraw 7.1.0.0 (upscaling FSR)
SHA_FSR=5e4f814de1f7cb5b1ddae857e325fcfcc1868798a03ea782cf06106503ef2c7e
SHA_FSR1=714aefb863d42e21d876dde55b8c2c6748773426ffe6393e36a25b6d6c6e0de8
SHA_CF=6957105acaf646bd45a85f651057bde93738a7124dc41d6324f8abfe530a7264         # cloudflared 2026.12.2
OFF=1855906   # il gioco vero dentro il Peggle.exe di Steam

fail() { echo; echo "ERRORE: $*"; echo "Nessun file del gioco e' stato modificato."; exit 1; }
sha() { if [ -f "$1" ]; then sha256sum "$1" | cut -d' ' -f1; fi; }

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

# Usa l'originale in uso, oppure il backup quando il launcher e' gia' installato.
is_mod() { [ -f "$1" ] && LC_ALL=C grep -aq -e "peggle-online" -e "PeggleOnline" "$1"; }
if ! is_mod Peggle.exe; then GAME_EXE=Peggle.exe
elif [ -f Peggle_steam.exe ]; then GAME_EXE=Peggle_steam.exe
else fail "Peggle.exe originale non trovato. Verifica i file del gioco su Steam e riprova."; fi

GAME_HASH=$(sha "$GAME_EXE")
EXPECTED_GAME=
case "$GAME_HASH" in
  "$SHA_STEAM") EXPECTED_GAME=$SHA_GAME ;;
  "$SHA_EXE_102") EXPECTED_GAME=$SHA_GAME_102 ;;
  "$SHA_GAME_102") EXPECTED_GAME=$SHA_GAME_102; OFF=0 ;;
  *)
    echo "ATTENZIONE: versione di Peggle non riconosciuta (SHA-256 $GAME_HASH)."
    echo "  Installo lo stesso; la modalita' online resta spenta."
    ;;
esac
if [ "$(sha bass_orig.dll)" = "$SHA_BASSORIG" ] || [ "$(sha bass.dll)" = "$SHA_BASSORIG" ]; then :
elif [ "$GAME_HASH" != "$SHA_STEAM" ] && { [ -f bass_orig.dll ] || { [ -f bass.dll ] && ! is_mod bass.dll; }; }; then :
else fail "bass.dll originale non trovata. Verifica i file del gioco su Steam e riprova."; fi

T=$(mktemp -d "$G/.peggle-online-XXXXXX"); trap 'rm -rf "$T"' EXIT
get() {   # url file sha
  echo "Scarico $2..."
  if ! curl -fsSL --retry 3 "$1" -o "$T/$2"; then fail "download di $2 non riuscito (connessione?)"; fi
  if [ "$(sha "$T/$2")" != "$3" ]; then fail "$2 scaricato non e' quello atteso"; fi
}
if [ -z "$EXPECTED_GAME" ]; then   # il gioco vero e' il secondo eseguibile dentro quello di Steam (o il file intero, se non c'e' il DRM)
  OFF=$(LC_ALL=C grep -obUaP '\x4d\x5a\x90\x00\x03\x00\x00\x00' "$GAME_EXE" | cut -d: -f1 | sed -n 2p || :)
  OFF=${OFF:-0}
fi
tail -c +$((OFF + 1)) "$GAME_EXE" > "$T/PeggleGame.exe"
if [ -n "$EXPECTED_GAME" ]; then [ "$(sha "$T/PeggleGame.exe")" = "$EXPECTED_GAME" ] || fail "estrazione del gioco non riuscita"
else [ "$(head -c 2 "$T/PeggleGame.exe")" = MZ ] || fail "estrazione del gioco non riuscita"
  echo "  Gioco estratto: SHA-256 $(sha "$T/PeggleGame.exe")"; fi
get "$BASE/bass.dll" bass.dll "$SHA_BASS"
get "$BASE/PeggleLauncher.exe" PeggleLauncher.exe "$SHA_LAUNCHER"
get "$BASE/ddraw.dll" ddraw.dll "$SHA_DDRAW"
get "$BASE/fsr.glsl" fsr.glsl "$SHA_FSR"
get "$BASE/fsr.glsl.pass1" fsr.glsl.pass1 "$SHA_FSR1"
if [ "$(sha cloudflared.exe)" != "$SHA_CF" ]; then get "$CF" cloudflared.exe "$SHA_CF"; fi

# applica: prima copia gli originali, poi sostituisci (rename nella stessa cartella)
if [ "$GAME_EXE" = Peggle.exe ] && [ "$(sha Peggle_steam.exe)" != "$GAME_HASH" ]; then
  cp -p Peggle.exe "$T/Peggle_steam.exe"
  mv -f "$T/Peggle_steam.exe" Peggle_steam.exe
fi
[ -f bass_orig.dll ] || cp -p bass.dll bass_orig.dll
mv -f "$T/PeggleGame.exe" PeggleGame.exe
mv -f "$T/bass.dll" bass.dll
mv -f "$T/ddraw.dll" ddraw.dll
mkdir -p Shaders/interpolation
mv -f "$T/fsr.glsl" "$T/fsr.glsl.pass1" Shaders/interpolation/
if [ -f "$T/cloudflared.exe" ]; then mv -f "$T/cloudflared.exe" cloudflared.exe; fi
mv -f "$T/PeggleLauncher.exe" Peggle.exe       # per ultimo: Steam avvia la finestrella solo se tutto e' a posto
[ -f peggle-online.ini ] || printf '[online]\nsblocca=1\n' > peggle-online.ini

echo
echo "Fatto! Avvia Peggle da Steam: si apre una finestrella."
echo "  Chi ospita clicca 'Ospita' e da' il codice di 4 cifre all'amico."
echo "  L'amico scrive il codice e clicca 'Unisciti'."
echo "Poi entrambi: Duello -> Play a Friend -> Play Now."
echo "Per togliere la mod: Steam -> Peggle -> Proprieta' -> File installati -> Verifica integrita',"
echo "  poi cancella ddraw.dll dalla cartella del gioco."
