# Source this to have the tools in a shell: . scripts/env.sh
GODFIELD_VITA_TOOLS="${GODFIELD_VITA_TOOLS:-$HOME/.local/share/godfield-vita}"
export GODFIELD_VITA_TOOLS VITASDK="$GODFIELD_VITA_TOOLS/vitasdk"
# /tmp is often in memory and too small for compilers and packages.
export TMPDIR="$GODFIELD_VITA_TOOLS/tmp"
mkdir -p "$TMPDIR"
# Each job of the compiler takes up to half a gigabyte.
export CMAKE_BUILD_PARALLEL_LEVEL="${CMAKE_BUILD_PARALLEL_LEVEL:-6}"
export PATH="$VITASDK/bin:$GODFIELD_VITA_TOOLS/env/bin:$PATH"
