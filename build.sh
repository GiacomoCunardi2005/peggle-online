#!/bin/sh
# Builds bass.dll (proxy + mod) and PeggleLauncher.exe with Zig (https://ziglang.org, 0.17.1),
# exactly as the installers do on the player's PC. ZIG=/path/to/zig to use a specific one.
# stop at the first error
set -e
cd "$(dirname "$0")"
ZIG=${ZIG:-zig}
"$ZIG" cc -target x86-windows-gnu -O2 -shared -o bass.dll mod.c upnp.cpp bass.def \
  -lws2_32 -lole32 -loleaut32 -luuid -lwinhttp -lbcrypt
"$ZIG" cc -target x86-windows-gnu -O2 -Wl,--subsystem,windows -o PeggleLauncher.exe launcher.c -lwinhttp -lbcrypt -lgdi32
