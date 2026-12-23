#!/bin/bash
# Builds and runs the D3D11 tests (tests/d3d11) through the native Metal runtime.
# Most tests compile HLSL at run time and need Microsoft's d3dcompiler_47.dll (x64), which we cannot include:
# many Windows games ship it, and it is part of the Windows SDK. Pass its path in D3DCOMPILER; without it those
# tests are reported as SKIP.
# usage: [D3DCOMPILER=/path/to/d3dcompiler_47.dll] tools/run_d3d11_tests.sh
set -uo pipefail
. "$(dirname "$0")/env.sh"
RUNNER="${IZZ_RUNNER:-$CARGO_TARGET_DIR/release/port-runner}"
[ -x "$RUNNER" ] || { echo "runner not built: $RUNNER (run tools/bootstrap.sh)"; exit 2; }
[ -z "${D3DCOMPILER:-}" ] || [ -f "$D3DCOMPILER" ] || { echo "no such file: $D3DCOMPILER"; exit 2; }
export PORT_SHADER_COMPILER=native PORT_CHILD_STDIO=1 AW2_LEGACY_BARRIERS="${AW2_LEGACY_BARRIERS:-0}"
OUT="$IZZ_DEV/build/tests/d3d11"; mkdir -p "$OUT"; rm -f "$OUT"/*.result

run_one() { # test directory -> writes $OUT/<name>.result
    local dir=$1 name w line v args=()
    name=$(basename "$dir"); w="$OUT/$name"; mkdir -p "$w"
    if grep -q 'd3dcompiler' "$dir/main.c"; then
        [ -n "${D3DCOMPILER:-}" ] || { printf '%-22s SKIP  needs D3DCOMPILER\n' "$name"; return; }
        cp "$D3DCOMPILER" "$w/d3dcompiler_47.dll"
    fi
    case $name in
        06_*) # uses two shaders dumped from the game (F10 frame trace); they are not ours to distribute
            [ -f "$dir/pack.dxbc" ] || { printf '%-22s SKIP  needs pack.dxbc / unpack.dxbc from your own game\n' "$name"; return; }
            cp "$dir"/*.dxbc "$w/"; args=(-- point game) ;;
        09_*) args=(-- 2000 q) ;;
    esac
    zig cc -target x86_64-windows-gnu -O1 -std=gnu11 "$dir/main.c" -o "$w/t.exe" -ld3d11 -ldxgi -ldxguid 2> "$w/build.log" ||
        { printf '%-22s FAIL  build: %s\n' "$name" "$w/build.log"; return; }
    (cd "$w" && "$RUNNER" --pe ./t.exe --drive-c ./dc --timeout-secs 90 ${args[@]+"${args[@]}"} > out.log 2>&1)
    line=$(grep -h 'IZZ_RESULT' "$w/out.log" | tail -1)
    case "$line" in *PASS*|*DONE*) v=PASS ;; *) v=FAIL ;; esac
    printf '%-22s %-5s %s\n' "$name" "$v" "${line:-no result, see $w/out.log}"
}

# The tests are independent programs: run up to four at a time.
i=0
for src in "$IZZ_ROOT"/tests/d3d11/*/main.c; do
    d=$(dirname "$src"); run_one "$d" > "$OUT/$(basename "$d").result" &
    i=$((i+1)); [ $((i % 4)) -eq 0 ] && wait
done
wait
cat "$OUT"/*.result
! grep -q ' FAIL ' "$OUT"/*.result
