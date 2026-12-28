#!/usr/bin/env bash
# Builds everything that runs on the PC, in build/host.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
[[ -f assets/gfx/manifest.json ]] || python tools/build_assets.py
CXX=x86_64-conda-linux-gnu-g++ CC=x86_64-conda-linux-gnu-gcc \
    cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS_RELWITHDEBINFO="-O1 -g1" -DCMAKE_PREFIX_PATH="$GODFIELD_VITA_TOOLS/env" -DCMAKE_BUILD_RPATH="$GODFIELD_VITA_TOOLS/env/lib" >/dev/null
cmake --build build/host -- -k 0 "$@"
