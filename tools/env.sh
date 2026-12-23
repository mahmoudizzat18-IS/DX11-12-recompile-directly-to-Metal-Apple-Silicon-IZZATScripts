# Source this: . tools/env.sh
# Heavy trees live in the APFS sparse image  <workspace>/dev.sparsebundle, mounted at /Volumes/IZZDEV
# (symlinked as <workspace>/dev). exFAT is avoided for builds: it creates ._* AppleDouble files
# that break globbing builds, and its 256 KiB clusters inflate small-file trees ~10x.
IZZ_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")/.." && pwd)"
# Set IZZ_DEV to a folder on an APFS disk to work without the image.
IZZ_DEV="${IZZ_DEV:-/Volumes/IZZDEV}"
if [ ! -d "$IZZ_DEV/upstream" ] && [ "$IZZ_DEV" = /Volumes/IZZDEV ]; then hdiutil attach -nobrowse "$IZZ_ROOT/dev.sparsebundle" >/dev/null || return 1; fi
export IZZ_ROOT IZZ_DEV
export RUSTUP_HOME="$IZZ_DEV/toolchains/rustup"
export CARGO_HOME="$IZZ_DEV/toolchains/cargo"
export CARGO_TARGET_DIR="$IZZ_DEV/build/cargo-target"
export PATH="$CARGO_HOME/bin:$IZZ_DEV/toolchains/zig:$PATH"
export TMPDIR="$IZZ_DEV/build/tmp/"; mkdir -p "$TMPDIR"
