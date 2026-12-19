#!/bin/sh
# release.sh vX.Y : point the installers and the README at tag vX.Y (then commit, tag and push).
# Nothing is built here: the installers compile the mod on each player's PC from that tag's source.
# Usage: ./release.sh v4.4, then commit, `git tag v4.4`, push, and create the GitHub release with the .cmd files.
set -e
cd "$(dirname "$0")"
sed -i "s/^TAG=.*/TAG=$1/" install.sh
sed -i "s/^\$tag .*/\$tag  = '$1'/" install.ps1
sed -i "s|peggle-online/v[0-9.]*/install|peggle-online/$1/install|" Install-Peggle-Online.cmd Install-Peggle-Deluxe-Online.cmd Install-Peggle-Nights-Online.cmd Install-Peggle-Extreme-Online.cmd README.md install.sh install.ps1
