#!/usr/bin/env bash
# Sends the program to a Vita that has the app installed and the vitacompanion plugin, and starts it: scripts/deploy.sh <ip of the Vita>
# With --log it only shows what the app wrote down since its last start, for which any FTP server on the Vita will do.
# With --all it sends the pictures, sounds and texts too. The first time, install the .vpk with VitaShell.
set -euo pipefail
cd "$(dirname "$0")/.."
vita=${1:?Which address does the Vita have?}
app=GODF00001
if [[ ${2:-} == --log ]]; then exec curl -fsS --connect-timeout 5 "ftp://$vita:1337/ux0:/data/godfield-vita/log.txt"; fi
printf 'quit %s\n' GODF00001 | timeout 5 bash -c "cat >/dev/tcp/$vita/1338" || { echo "vitacompanion does not answer on $vita:1338"; exit 1; }
sleep 1
send() { curl -fsS --connect-timeout 5 --ftp-create-dirs -T "$1" "ftp://$vita:1337/ux0:/app/$app/$2"; }
if [[ ${2:-} == --all ]]; then find assets -type f | while read -r file; do echo "$file"; send "$file" "$file" </dev/null; done; fi
send build/vita/eboot.bin eboot.bin
printf 'launch %s\n' $app | timeout 5 bash -c "cat >/dev/tcp/$vita/1338"
