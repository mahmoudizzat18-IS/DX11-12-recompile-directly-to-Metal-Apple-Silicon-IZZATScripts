#!/bin/bash
# Builds the whole environment from scratch. Safe to run again: finished steps are skipped.
#   1. APFS sparse image  <workspace>/dev.sparsebundle  mounted at /Volumes/IZZDEV  (symlink <workspace>/dev)
#      or, if IZZ_DEV is set, that folder (it must be on an APFS disk)
#   2. Upstream clones pinned to UPSTREAM_LOCK.json, with our patch queue applied on branch izz/patches
#   3. Rust (rustup), zig 0.17.1 (sha256-checked), DXC from source, Python venv
#   4. port-runner, its shader helper dxil-metald, and the test programs
# Nothing is installed outside the workspace/image. See REQUIREMENTS.md.
# usage: tools/bootstrap.sh [--all-upstreams]   (also clone the repositories used only as design references)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
ALL=0; [ "${1:-}" = --all-upstreams ] && ALL=1

# 0. prerequisites
missing=()
for t in git cmake ninja curl python3 uv; do
    command -v "$t" >/dev/null || missing+=("$t")
done
[ "$(uname -m)" = arm64 ] || { echo "error: an Apple Silicon Mac is required"; exit 1; }
[ ${#missing[@]} -eq 0 ] || { echo "error: missing: ${missing[*]}   (brew install ${missing[*]})"; exit 1; }
xcodebuild -version >/dev/null 2>&1 || { echo "error: full Xcode is required (xcode-select must point at it)"; exit 1; }
xcrun --sdk macosx --find metallib >/dev/null 2>&1 || {
    echo "error: Apple's Metal Toolchain is missing. Install it with: xcodebuild -downloadComponent MetalToolchain"; exit 1; }

if [ -z "${IZZ_DEV:-}" ]; then
    if [ ! -d dev.sparsebundle ]; then hdiutil create -size 72g -type SPARSEBUNDLE -fs APFS -volname IZZDEV dev.sparsebundle; fi
    [ -d /Volumes/IZZDEV ] || hdiutil attach -nobrowse dev.sparsebundle
    [ -L dev ] || ln -s /Volumes/IZZDEV dev
    export IZZ_DEV=/Volumes/IZZDEV
fi
D=$IZZ_DEV; mkdir -p "$D/upstream" "$D/toolchains" "$D/third_party" "$D/build" "$D/logs"

# 2. upstream at pinned commits
python3 - "$ROOT/UPSTREAM_LOCK.json" $ALL <<'EOF' | while read -r name url commit; do
import json,sys
for r in json.load(open(sys.argv[1]))["repositories"]:
    if sys.argv[2] == "1" or r["name"] in ("apple-silicon-port-factory", "decanter"): print(r["name"], r["url"], r["commit"])
EOF
    R="$D/upstream/$name"
    # only the pinned commit, not the whole history
    [ -d "$R/.git" ] || { git init -q "$R"; git -C "$R" remote add origin "$url"; }
    n=$( (ls "$ROOT/patches/$name"/*.patch 2>/dev/null || true) | wc -l | tr -d ' ')
    if [ "$n" -gt 0 ] && [ "$(git -C "$R" rev-list --count "$commit..izz/patches" 2>/dev/null)" = "$n" ]; then
        echo "$name: $n patches already applied"; continue
    fi
    git -C "$R" cat-file -e "$commit" 2>/dev/null || { echo "$name: downloading"; git -C "$R" fetch -q --depth 1 origin "$commit"; }
    git -C "$R" checkout -q "$commit"
    if [ "$n" -gt 0 ]; then
        git -C "$R" checkout -q -B izz/patches "$commit"
        git -C "$R" -c user.name=IZZATscripts -c user.email=noreply@localhost am -q "$ROOT/patches/$name"/*.patch
        echo "$name: applied $n patches"
    fi
done

. "$ROOT/tools/env.sh"
# 3. toolchains: independent downloads, side by side
get_rust() {
    [ -x "$CARGO_HOME/bin/cargo" ] && return
    curl -sSf https://sh.rustup.rs -o "$TMPDIR/rustup-init.sh"
    sh "$TMPDIR/rustup-init.sh" -y --no-modify-path --profile minimal --default-toolchain stable
}
get_zig() {
    [ -x "$D/toolchains/zig/zig" ] && return
    local z=zig-aarch64-macos-0.17.1
    cd "$D/toolchains"
    curl -sSfLO "https://ziglang.org/download/0.17.1/$z.tar.xz"
    echo "75f1bc7a1e9852f17ec9a0c1895f767c4ec56d46bc8a834920eece1d0359dd8d  $z.tar.xz" | shasum -a 256 -c
    tar xf "$z.tar.xz"; mv "$z" zig; rm "$z.tar.xz"
}
get_dxc_source() {
    [ -f "$D/third_party/dxc-src/.izz-complete" ] && return
    [ -x "$D/third_party/dxc-build/bin/dxc" ] && return
    rm -rf "$D/third_party/dxc-src"
    git clone -q --depth 1 --recurse-submodules --shallow-submodules https://github.com/microsoft/DirectXShaderCompiler.git "$D/third_party/dxc-src"
    touch "$D/third_party/dxc-src/.izz-complete"
}
get_python() {
    [ -f "$D/venv/.izz-complete" ] && return
    [ -x "$D/venv/bin/python" ] || uv venv -q --python 3.12 "$D/venv"
    uv pip install -q --python "$D/venv/bin/python" numpy capstone pefile unicorn lief
    touch "$D/venv/.izz-complete"
}
echo "downloading Rust, zig, DXC source and Python packages"
pids=()
for step in get_rust get_zig get_dxc_source get_python; do
    (set -e; $step) > "$D/logs/$step.log" 2>&1 & pids+=("$!:$step")
done
for p in "${pids[@]}"; do
    wait "${p%%:*}" || { echo "error: ${p#*:} failed:"; tail -20 "$D/logs/${p#*:}.log"; exit 1; }
done
if [ ! -x "$D/third_party/dxc-build/bin/dxc" ]; then
    echo "building DXC"
    cmake -S "$D/third_party/dxc-src" -B "$D/third_party/dxc-build" -G Ninja -C "$D/third_party/dxc-src/cmake/caches/PredefinedParams.cmake" \
        -DCMAKE_BUILD_TYPE=Release -DLLVM_ENABLE_ASSERTIONS=OFF -DHLSL_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_TESTS=OFF \
        -DCLANG_INCLUDE_TESTS=OFF -DSPIRV_BUILD_TESTS=OFF -DENABLE_SPIRV_CODEGEN=OFF >/dev/null
    ninja -C "$D/third_party/dxc-build" dxc
fi

# 4. builds
echo "building the runtime"
(cd "$D/upstream/apple-silicon-port-factory" && cargo build --release -p port-loader --bin port-runner &&
    cargo build --release -p dxil-metal --bin dxil-metald)
"$ROOT/tools/build_tests.sh"
echo "bootstrap complete"
