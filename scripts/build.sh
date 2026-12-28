#!/usr/bin/env bash
# Makes build/vita/godfield-vita.vpk. With --assets it converts the pictures, sounds and texts again.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
if [[ ${1:-} == --assets || ! -f assets/gfx/manifest.json || ! -f assets/cacert.pem || ! -f sce_sys/icon0.png ]]; then python tools/build_assets.py; fi
cmake -S . -B build/vita -G Ninja --toolchain "$VITASDK/share/vita.toolchain.cmake" >/dev/null
cmake --build build/vita -- -k 0
ls -l build/vita/godfield-vita.vpk
