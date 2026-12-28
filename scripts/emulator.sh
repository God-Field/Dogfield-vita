#!/usr/bin/env bash
# Runs the last build in Vita3K, which it downloads the first time. Its memory card is in the folder of the tools, so other uses
# of Vita3K are left alone. Buttons: arrows, X cross, C circle, V triangle, Z square, Q and E for L and R, Enter for Start.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh
home="$GODFIELD_VITA_TOOLS/vita3k"
if [[ ! -x $home/squashfs-root/AppRun ]]; then
    mkdir -p "$home"
    curl -fL https://github.com/Vita3K/Vita3K/releases/download/continuous/Vita3K-x86_64.AppImage -o "$home/Vita3K.AppImage"
    chmod +x "$home/Vita3K.AppImage"
    (cd "$home" && ./Vita3K.AppImage --appimage-extract >/dev/null)
    rm "$home/Vita3K.AppImage"
fi
card="$home/data/Vita3K/Vita3K/ux0"
app="$card/app/GODF00001"
mkdir -p "$card/user"
rm -rf "$app"
python -m zipfile -e "${VPK:-build/vita/godfield-vita.vpk}" "$app"
export XDG_DATA_HOME="$home/data" XDG_CONFIG_HOME="$home/config" XDG_CACHE_HOME="$home/cache"
echo "The log of the app: $card/data/godfield-vita/log.txt"
exec "$home/squashfs-root/AppRun" --frontend sdl -B Vulkan "$@" -r GODF00001
