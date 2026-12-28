#!/usr/bin/env bash
# Installs everything that the port needs, without root: the PC's tools, VitaSDK with its libraries, and Dogfield.
# What is there already stays, so it can run again. Linux on x86-64, or WSL.
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/env.sh

VDPM_COMMIT=3e1cef9b2cfea36dba0ce7b03f32ee6c52499e3b
VDPM_SHA256=d578abb9954962500faae652327c65778da93aecc57179ef62ccc202f495cbc7
export VITASDK_CHANNEL=2026.08
DOGFIELD_COMMIT=58f1dc210429a20f41dd5ee90ae738e4fed4c99a
MODS_COMMIT=c2e10ae692af5159d5eef8cc5b2596e886c0b95a

mkdir -p "$GODFIELD_VITA_TOOLS/bin"
export MAMBA_ROOT_PREFIX="$GODFIELD_VITA_TOOLS/mamba"
mamba="$GODFIELD_VITA_TOOLS/bin/micromamba"
if [[ ! -x $mamba ]]; then
    echo "== micromamba"
    curl -fsSL https://github.com/mamba-org/micromamba-releases/releases/latest/download/micromamba-linux-64 -o "$mamba.new"
    chmod +x "$mamba.new"
    mv "$mamba.new" "$mamba"
fi
echo "== The PC's tools"
if [[ -d $GODFIELD_VITA_TOOLS/env/conda-meta ]]; then action=install; else action=create; fi
"$mamba" "$action" -y -q -p "$GODFIELD_VITA_TOOLS/env" -f scripts/environment.yml

if [[ ! -d $VITASDK ]]; then
    echo "== VitaSDK $VITASDK_CHANNEL"
    installer=$(mktemp)
    trap 'rm -f "$installer"' EXIT
    curl -fsSL "https://raw.githubusercontent.com/vitasdk/vdpm/$VDPM_COMMIT/bootstrap-vitasdk.sh" -o "$installer"
    echo "$VDPM_SHA256  $installer" | sha256sum -c --quiet
    bash "$installer" --install-dir "$VITASDK"
fi
echo "== The Vita's libraries"
VDPM_NONINTERACTIVE=1 vdpm install libvita2d curl zlib libpng libjpeg-turbo freetype

echo "== Dogfield"
if [[ ! -d vendor/Dogfield ]]; then
    git clone -q https://github.com/God-Field/Dogfield.git vendor/Dogfield
    git -C vendor/Dogfield checkout -q --detach "$DOGFIELD_COMMIT"
fi
if [[ ! -d vendor/Dogfield/mods/_default ]]; then # the tests play with them
    git clone -q https://github.com/God-Field/Dogfield-mods.git vendor/Dogfield/mods
    git -C vendor/Dogfield/mods checkout -q --detach "$MODS_COMMIT"
fi
[[ -d vendor/Dogfield/node_modules ]] || (cd vendor/Dogfield && npm ci --no-audit --no-fund)
echo "Ready. Next: scripts/build.sh"
