#!/usr/bin/env bash
# Runs test_net against a new server on a free port, with data of its own.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
data=$(mktemp -d)
port=$(python -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')
flash=$(python -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])')
HOST=127.0.0.1 FLASH_PORT=$flash DATA_DIR=$data scripts/server.sh "$port" >"$data/log" 2>&1 &
server=$!
trap 'kill $server 2>/dev/null; wait $server 2>/dev/null || true; rm -rf "$data"' EXIT
for _ in $(seq 150); do
    curl -fs "http://127.0.0.1:$port/" -o /dev/null && break
    kill -0 $server 2>/dev/null || { cat "$data/log"; exit 1; }
    sleep 0.2
done
"$1" "http://127.0.0.1:$port" || { tail -20 "$data/log"; exit 1; }
