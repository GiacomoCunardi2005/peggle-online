#!/usr/bin/env bash
# Peggle Online - installs the mod on Linux (Steam + Proton).
# Usage: curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.4/install.sh | PEGGLE_GAME=deluxe bash
# Peggle Nights / Extreme (PEGGLE_GAME=extreme): curl -fsSL https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.4/install.sh | PEGGLE_GAME=nights bash
# The mod is compiled here from its public source (the files of this tag), with the Zig compiler
# downloaded from ziglang.org. Zig, cnc-ddraw and cloudflared come from their official releases and
# are checked against the SHA-256 below before anything runs; no game file is touched before that.
#
# Steps: find the game -> check it is a known Steam build -> extract the real game from Steam's wrapper
# -> download and verify the compiler -> download this tag's source and compile the mod -> download the
# extras -> only then back up the originals and put the new files in place. Any failure before the last
# step leaves the game folder exactly as it was (everything is prepared in a temporary folder).
#
# Options (environment variables): PEGGLE_GAME = deluxe / nights / extreme, PEGGLE_DIR = game folder
# when it is not in a standard Steam library. SRC, CNC, CF override download locations (for testing).
#
# -e stop at the first failing command, -u unset variables are errors, -o pipefail a pipe fails if any part fails
set -euo pipefail
# Release this installer belongs to: the source compiled is the one of the same tag.
TAG=v4.4
SRC=${SRC:-https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/$TAG}
ZIG_VER=0.17.1
SHA_ZIG_X64=3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a     # zig-x86_64-linux-0.17.1.tar.xz
SHA_ZIG_ARM=a1546d5646eb184437918d6635ca6b762a0e889eac09cef720ee7a1ed3fe7795     # zig-aarch64-linux-0.17.1.tar.xz
CNC=${CNC:-https://github.com/FunkyFr3sh/cnc-ddraw/releases/download/v7.1.0.0/cnc-ddraw.zip}
SHA_CNC=0b13ab89a64c9918189b1dadd449ef6ed3cb3b7b19cabd96d8adbd95505bb908          # cnc-ddraw 7.1.0.0 (FSR upscaling)
CF=${CF:-https://github.com/cloudflare/cloudflared/releases/download/2026.12.2/cloudflared-windows-amd64.exe}
# SHA-256 of every file we know or download. The game files identify the supported builds; the
# downloads are pinned so a changed or tampered file is refused before it runs.
SHA_STEAM=d37a37e305e468dc48fd88eeb4e1056a086881e1be14f66f3590c99a88c44d4c      # Steam Peggle.exe 1.01
SHA_EXE_102=5cb305a61506065978b4befd619662523cb1a934c9bcbcfcf51c7042241122fa    # Peggle.exe 1.0.2
SHA_GAME_102=020c9c6a64cd3dc3b5106a8cd503100313089dbc77e28022139683c7065d9bc3   # extracted game 1.0.2
SHA_BASSORIG=3627adef7e04dd7aa9b8e116d0afc11dcee40d0e09d573210a4f86bdc81a80b6   # original bass.dll
SHA_GAME=fb5236ffd85fae4c66378d0367d01fed4230b9d4db73d24dff754e9919177a13       # game without the DRM launcher
SHA_CF=6957105acaf646bd45a85f651057bde93738a7124dc41d6324f8abfe530a7264         # cloudflared 2026.12.2
# The Steam executables are PopCap DRM wrappers with the real game appended at a fixed offset (bytes);
# the installer cuts it out as PeggleGame.exe, which the launcher then runs directly.
OFF=1855906   # the real game inside Steam's Peggle.exe
SHA_NIGHTS_EXE=98bb17b774eaf6eeb07df5979e1f008846722c73dd31c0a6e2eede6933c38352   # Steam PeggleNights.exe
SHA_NIGHTS_GAME=63831a348ef9f3f0af8637aa9a86fc615ace184002b846e13bce9647b4551e4c  # game inside it
OFF_NIGHTS=1925538
SHA_EXTREME_EXE=a6983e8fa10dc311455cc1bf6180bd4adce1fa92f72e513acaa14f28f3e89c7f   # Steam PeggleExtreme.exe
SHA_EXTREME_GAME=d8091f6393652c8c2196b7f72c5c4d2fd56af6b96b6257f152bcd3ac0a9f82b9  # game inside it

# Which game: folder name in steamapps/common, the executable Steam starts, and where its original is kept.
case "${PEGGLE_GAME:-deluxe}" in
  nights|Nights) NAME="Peggle Nights"; EXE=PeggleNights.exe; BACKUP=PeggleNights_steam.exe ;;
  extreme|Extreme) NAME="Peggle Extreme"; EXE=PeggleExtreme.exe; BACKUP=PeggleExtreme_steam.exe ;;
  *)             NAME="Peggle Deluxe"; EXE=Peggle.exe;       BACKUP=Peggle_steam.exe ;;
esac

# Helpers: stop with a message (nothing was changed yet), and SHA-256 of a file (empty if missing).
fail() { echo; echo "ERROR: $*"; echo "No game file was modified."; exit 1; }
sha() { if [ -f "$1" ]; then sha256sum "$1" | cut -d' ' -f1; fi; }

# Find the game: every Steam library listed in libraryfolders.vdf of the usual Steam installs
# (native, the ~/.steam link, Flatpak), looking for steamapps/common/<game>/<exe>.
G=${PEGGLE_DIR:-}
if [ -z "$G" ]; then
  for s in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam"; do
    vdf="$s/steamapps/libraryfolders.vdf"; [ -f "$vdf" ] || continue
    while IFS= read -r lib; do
      if [ -f "$lib/steamapps/common/$NAME/$EXE" ]; then G="$lib/steamapps/common/$NAME"; break 2; fi
    done < <(echo "$s"; grep -oP '"path"\s*"\K[^"]+' "$vdf")
  done
fi
if [ -z "$G" ] || [ ! -f "$G/$EXE" ]; then fail "$NAME not found. Give the folder: ... | PEGGLE_DIR=\"/path/to/$NAME\" bash"; fi
cd "$G"; echo "Game folder: $G"

# Use the original in place, or the backup when the launcher is already installed.
# is_mod: does this file contain our launcher's marker strings? (= the mod is already installed, and the
# original Steam executable is the backup.) Running the installer again therefore updates cleanly.
is_mod() { [ -f "$1" ] && LC_ALL=C grep -aq -e "peggle-online" -e "PeggleOnline" "$1"; }
if ! is_mod "$EXE"; then GAME_EXE=$EXE
elif [ -f "$BACKUP" ]; then GAME_EXE=$BACKUP
else fail "Original $EXE not found. Verify the game files in Steam and try again."; fi

# Which build is it? Sets the SHA-256 the extracted game must have, and its offset when it differs.
# Unknown builds are still installed (the launcher then starts them in solo mode), but nothing is guessed.
GAME_HASH=$(sha "$GAME_EXE")
EXPECTED_GAME=
case "$GAME_HASH" in
  "$SHA_STEAM") EXPECTED_GAME=$SHA_GAME ;;
  "$SHA_EXE_102") EXPECTED_GAME=$SHA_GAME_102 ;;
  "$SHA_GAME_102") EXPECTED_GAME=$SHA_GAME_102; OFF=0 ;;
  "$SHA_NIGHTS_EXE") EXPECTED_GAME=$SHA_NIGHTS_GAME; OFF=$OFF_NIGHTS ;;
  "$SHA_EXTREME_EXE") EXPECTED_GAME=$SHA_EXTREME_GAME ;;
  *)
    echo "WARNING: unrecognised Peggle version (SHA-256 $GAME_HASH)."
    echo "  Installing anyway; online mode stays off."
    ;;
esac
# The original bass.dll must be there (in place, or already saved as bass_orig.dll): the mod forwards
# all sound calls to it. For builds other than Deluxe 1.01 any non-mod bass.dll is accepted.
if [ "$(sha bass_orig.dll)" = "$SHA_BASSORIG" ] || [ "$(sha bass.dll)" = "$SHA_BASSORIG" ]; then :
elif [ "$GAME_HASH" != "$SHA_STEAM" ] && { [ -f bass_orig.dll ] || { [ -f bass.dll ] && ! is_mod bass.dll; }; }; then :
else fail "Original bass.dll not found. Verify the game files in Steam and try again."; fi

# Temporary work folder inside the game folder (same disk, so the final moves are instant renames);
# removed on exit whatever happens (trap).
T=$(mktemp -d "$G/.peggle-online-XXXXXX"); trap 'rm -rf "$T"' EXIT
# Download url to $T/file with a progress bar and refuse it unless its SHA-256 is the expected one.
get() {   # url file sha
  echo "Downloading $2..."
  if ! curl -fL --progress-bar --retry 3 "$1" -o "$T/$2"; then fail "download of $2 failed (connection?)"; fi
  if [ "$(sha "$T/$2")" != "$3" ]; then fail "downloaded $2 is not the expected file"; fi
}
if [ -z "$EXPECTED_GAME" ]; then   # the real game is the second executable inside Steam's (or the whole file, without DRM)
  OFF=$(LC_ALL=C grep -obUaP '\x4d\x5a\x90\x00\x03\x00\x00\x00' "$GAME_EXE" | cut -d: -f1 | sed -n 2p || :)
  OFF=${OFF:-0}
fi
# Cut the real game out of Steam's executable and check it is exactly the expected file.
tail -c +$((OFF + 1)) "$GAME_EXE" > "$T/PeggleGame.exe"
if [ -n "$EXPECTED_GAME" ]; then [ "$(sha "$T/PeggleGame.exe")" = "$EXPECTED_GAME" ] || fail "game extraction failed"
else [ "$(head -c 2 "$T/PeggleGame.exe")" = MZ ] || fail "game extraction failed"
  echo "  Extracted game: SHA-256 $(sha "$T/PeggleGame.exe")"; fi
# compiler. In order of preference:
#   1. a zig of exactly this version already installed (in PATH): nothing to download;
#   2. the official archive downloaded by an earlier install, kept in ~/.cache/peggle-online and
#      checked against its SHA-256 again before every use (a changed file is ignored);
#   3. a fresh download from ziglang.org, then kept in that cache for the next install.
# Another zig version is not used: the build must be the same for everybody.
if command -v zig >/dev/null 2>&1 && [ "$(zig version 2>/dev/null)" = "$ZIG_VER" ]; then
  ZIG=$(command -v zig)
  echo "Using the Zig $ZIG_VER already installed: $ZIG"
else
  case "$(uname -m)" in
    x86_64) ZARCH=x86_64; SHA_ZIG=$SHA_ZIG_X64 ;;
    aarch64|arm64) ZARCH=aarch64; SHA_ZIG=$SHA_ZIG_ARM ;;
    *) fail "no Zig build for $(uname -m)" ;;
  esac
  ZT=zig-$ZARCH-linux-$ZIG_VER.tar.xz
  ZCACHE="${XDG_CACHE_HOME:-$HOME/.cache}/peggle-online"
  if [ "$(sha "$ZCACHE/$ZT")" = "$SHA_ZIG" ]; then
    echo "Using the compiler downloaded earlier ($ZCACHE/$ZT, SHA-256 checked)"
    ZTAR="$ZCACHE/$ZT"
  else
    get "https://ziglang.org/download/$ZIG_VER/$ZT" "$ZT" "$SHA_ZIG"
    ZTAR="$T/$ZT"
    # keep it for next time (written under another name first, so a half-copied file is never used)
    if mkdir -p "$ZCACHE" && cp "$T/$ZT" "$ZCACHE/$ZT.part" && mv -f "$ZCACHE/$ZT.part" "$ZCACHE/$ZT"; then
      echo "  (kept in $ZCACHE for the next install)"
    fi
  fi
  echo "Unpacking the compiler..."
  tar -xJf "$ZTAR" -C "$T" || fail "could not unpack $ZT"
  ZIG="$T/zig-$ZARCH-linux-$ZIG_VER/zig"
fi
# Zig's own build caches stay in the temporary folder (deleted at the end).
export ZIG_GLOBAL_CACHE_DIR="$T/zig-cache" ZIG_LOCAL_CACHE_DIR="$T/zig-cache"
# source of this exact tag, and the build
mkdir -p "$T/src"
# The same files you can read in the repository, at this installer's tag.
for f in mod.c ntfy.h game_build.h upnp.cpp bass.def launcher.c; do
  curl -fsSL --retry 3 "$SRC/$f" -o "$T/src/$f" || fail "download of $f failed (connection?)"
done
echo "Compiling the mod (about a minute)..."
# Compile for 32-bit Windows (the game is 32-bit; under Proton it runs as a Windows program too).
# bass.dll = the mod + forwarders to bass_orig.dll (bass.def); PeggleLauncher.exe = the small window,
# linked as a GUI program (no console). The hashes are printed so anyone can compare builds.
( cd "$T/src"
  "$ZIG" cc -target x86-windows-gnu -O2 -shared -o "$T/bass.dll" mod.c upnp.cpp bass.def \
    -lws2_32 -lole32 -loleaut32 -luuid -lwinhttp -lbcrypt
  "$ZIG" cc -target x86-windows-gnu -O2 -Wl,--subsystem,windows -o "$T/PeggleLauncher.exe" launcher.c -lwinhttp -lbcrypt -lgdi32
) || fail "compiling the mod failed"
echo "  bass.dll SHA-256 $(sha "$T/bass.dll")"
echo "  launcher SHA-256 $(sha "$T/PeggleLauncher.exe")"
if [ "${PEGGLE_UPSCALING:-1}" != 0 ]; then   # FSR upscaling (cnc-ddraw), every game; PEGGLE_UPSCALING=0 skips it
  get "$CNC" cnc-ddraw.zip "$SHA_CNC"
  python3 - "$T" <<'PY' || fail "could not unpack cnc-ddraw.zip"
import sys, zipfile, os
t = sys.argv[1]; z = zipfile.ZipFile(os.path.join(t, "cnc-ddraw.zip"))
for n in ("ddraw.dll", "Shaders/interpolation/fsr.glsl", "Shaders/interpolation/fsr.glsl.pass1"):
    open(os.path.join(t, os.path.basename(n)), "wb").write(z.read(n))
PY
fi
# cloudflared (the tunnel), Cloudflare's own Windows build; kept if the right version is already there.
if [ "$(sha cloudflared.exe)" != "$SHA_CF" ]; then get "$CF" cloudflared.exe "$SHA_CF"; fi

# apply: first copy the originals, then replace (rename in the same folder)
if [ "$GAME_EXE" = "$EXE" ] && [ "$(sha "$BACKUP")" != "$GAME_HASH" ]; then
  cp -p "$EXE" "$T/$BACKUP"
  mv -f "$T/$BACKUP" "$BACKUP"
fi
# Keep the original sound library: the mod forwards everything to it.
[ -f bass_orig.dll ] || cp -p bass.dll bass_orig.dll
mv -f "$T/PeggleGame.exe" PeggleGame.exe
mv -f "$T/bass.dll" bass.dll
if [ -f "$T/ddraw.dll" ]; then
  mv -f "$T/ddraw.dll" ddraw.dll
  mkdir -p Shaders/interpolation
  mv -f "$T/fsr.glsl" "$T/fsr.glsl.pass1" Shaders/interpolation/
fi
if [ -f "$T/cloudflared.exe" ]; then mv -f "$T/cloudflared.exe" cloudflared.exe; fi
mv -f "$T/PeggleLauncher.exe" "$EXE"       # last: Steam only starts the launcher window if everything is in place
# Default settings for a first install (an existing peggle-online.ini is kept as it is).
if [ ! -f peggle-online.ini ]; then
  printf '[online]\nunlock=1\n' > peggle-online.ini
fi

echo
echo "Done! Start $NAME from Steam: a small window opens."
echo "  The host clicks 'Host' and gives the 4-digit code to their friend."
echo "  The friend types the code and clicks 'Join'."
echo "Then both of you: Duel -> Play a Friend -> Play Now."
echo "To remove the mod: Steam -> $NAME -> Properties -> Installed Files -> Verify integrity."
if [ -f ddraw.dll ]; then echo "  Then delete ddraw.dll from the game folder."; fi
