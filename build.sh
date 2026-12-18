#!/bin/sh
# builds bass.dll (proxy + mod) with winegcc (wine >= 9 + clang/lld)
set -e
cd "$(dirname "$0")"
winegcc -b i686-windows -O2 -c mod.c -o mod.o
winegcc -b i686-windows -O2 -c upnp.cpp -o upnp.o
winegcc -b i686-windows -shared -o bass.dll mod.o upnp.o bass.spec -lws2_32 -lole32 -loleaut32 -luuid -lwinhttp
rm -f mod.o upnp.o
winegcc -b i686-windows -O2 -mwindows -o PeggleLauncher.exe launcher.c -lwinhttp
mv PeggleLauncher.exe.so PeggleLauncher.exe 2>/dev/null; true
