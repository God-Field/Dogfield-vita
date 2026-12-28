#!/usr/bin/env bash
# Runs the Dogfield server of vendor/ for the Vita to play on: scripts/server.sh [port]
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
export DATA_DIR="${DATA_DIR:-$PWD/build/server-data}"
cd vendor/Dogfield
[[ -d dist ]] || npm run build
exec node --import tsx server/start.ts "--port=${1:-8787}"
