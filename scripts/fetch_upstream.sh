#!/usr/bin/env bash
set -euo pipefail

mkdir -p external
cd external

if [ ! -d "rotu" ]; then
  git clone --depth 1 https://github.com/seilc/rotu.git
fi

if [ ! -d "SkiesOfArcadiaLegends-Recomp" ]; then
  git clone --depth 1 https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp.git
fi

echo "Done. Upstream references cloned into ./external/"
