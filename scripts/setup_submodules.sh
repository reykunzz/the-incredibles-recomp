#!/usr/bin/env bash
set -euo pipefail

echo "Adding ModernGekko and DolRecomp submodules (same architecture as SkiesOfArcadiaLegends-Recomp)..."
mkdir -p lib

if [ ! -d "lib/ModernGekko" ]; then
  git submodule add https://github.com/ExpansionPak/ModernGekko.git lib/ModernGekko
fi

if [ ! -d "lib/DolRecomp" ]; then
  git submodule add https://github.com/ExpansionPak/DolRecomp.git lib/DolRecomp
fi

git submodule update --init --recursive
echo "Done!"
