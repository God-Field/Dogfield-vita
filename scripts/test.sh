#!/usr/bin/env bash
# Builds the core for the PC and runs its tests, all at the same time.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
[[ -f assets/i18n/en.json ]] || python tools/build_assets.py texts
CXX=x86_64-conda-linux-gnu-g++ CC=x86_64-conda-linux-gnu-gcc \
    cmake -S . -B build/host -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS_RELWITHDEBINFO="-O1 -g1" -DCMAKE_PREFIX_PATH="$GODFIELD_VITA_TOOLS/env" -DCMAKE_BUILD_RPATH="$GODFIELD_VITA_TOOLS/env/lib" >/dev/null
cmake --build build/host
ctest --test-dir build/host --output-on-failure -j 3
