#!/bin/sh
# release.sh vX.Y : build, write the binaries' SHA-256 into the installers, publish the release
set -e
cd "$(dirname "$0")"
./build.sh
B=$(sha256sum bass.dll | cut -d' ' -f1); L=$(sha256sum PeggleLauncher.exe | cut -d' ' -f1)
sed -i "s/^SHA_BASS=.*/SHA_BASS=$B/; s/^SHA_LAUNCHER=.*/SHA_LAUNCHER=$L/; s/^TAG=.*/TAG=$1/" install.sh
sed -i "s/^\$SHA_BASS .*/\$SHA_BASS     = '$B'/; s/^\$SHA_LAUNCHER .*/\$SHA_LAUNCHER = '$L'/; s/^\$tag .*/\$tag  = '$1'/" install.ps1
sed -i "s|peggle-online/v[0-9.]*/install|peggle-online/$1/install|" Install-Peggle-Online.cmd Install-Peggle-Deluxe-Online.cmd Install-Peggle-Nights-Online.cmd Install-Peggle-Extreme-Online.cmd README.md install.sh install.ps1
echo "bass.dll $B"; echo "launcher $L"
