#!/bin/bash
# Runs the D3D12 conformance executables through the native Metal backend (ASPF port-runner) and
# records, per test: verdict, exit code, wall time, and every dynamic library loaded at runtime.
# A run FAILS the policy check if any prohibited runtime library is loaded.
#
# usage: tools/run_d3d12_tests.sh [test ...]      tests: 01_clear 02_triangle d12t (default: all)
set -uo pipefail
. "$(dirname "$0")/env.sh"
export MTL_HUD_ENABLED=1  # Metal Performance HUD on every test run
RUNNER="${IZZ_RUNNER:-$CARGO_TARGET_DIR/release/port-runner}"
T="$IZZ_DEV/build/tests"
STAMP=$(date +%Y%m%d-%H%M%S)
OUT="$IZZ_DEV/build/runs/$STAMP"
PROHIBITED='MoltenVK|libvulkan|vulkan-1|[Ww]ine|D3DMetal|libd3dshared|dxvk|vkd3d|Rosetta'
# /usr/lib/libRosetta.dylib is a libSystem dependency of EVERY arm64 process on macOS 27 (verified with a plain
# clang hello-world), so it is not evidence of translation. Translation is ruled out by the runner being
# arm64-only (lipo) instead; see verify_native.sh.
BASELINE='^/usr/lib/libRosetta\.dylib$'
mkdir -p "$OUT"
[ -x "$RUNNER" ] || { echo "runner not built: $RUNNER"; exit 2; }
tests=("$@"); [ ${#tests[@]} -eq 0 ] && tests=(01_clear 02_triangle d12t)
summary="$OUT/summary.tsv"; printf 'test\tverdict\texit\tseconds\tpolicy\tdetail\n' > "$summary"

run_one() { # name exe_path [extra files...]
    local name=$1 exe=$2; shift 2
    local d="$OUT/$name"; mkdir -p "$d"
    cp "$exe" "$d/"; for f in "$@"; do cp "$f" "$d/"; done
    local t0=$(python3 -c 'import time;print(time.time())')
    ( cd "$d" && PORT_CHILD_STDIO=1 DYLD_PRINT_LIBRARIES=1 "$RUNNER" --pe "$d/$(basename "$exe")" --timeout-secs 90 \
        > stdout.log 2> stderr.log ); local rc=$?
    local t1=$(python3 -c 'import time;print(time.time())')
    local secs=$(python3 -c "print(round($t1-$t0,2))")
    grep -o 'dyld\[[0-9]*\]: <[^>]*> .*' "$d/stderr.log" | sed 's/.*> //' | sort -u > "$d/loaded_images.txt"
    local policy=OK
    if grep -vE "$BASELINE" "$d/loaded_images.txt" | grep -qE "$PROHIBITED"; then policy=VIOLATION; fi
    local verdict detail
    if [ "$name" = d12t ]; then
        "$IZZ_DEV/venv/bin/python" "$IZZ_DEV/upstream/decanter/tests/d3d11/compare.py" \
            "$IZZ_DEV/upstream/decanter/tests/d3d12/ref" "$d" > "$d/compare.txt" 2>&1
        local crc=$?
        local pass=$(grep -cE '^(PASS|ALLOWED) ' "$d/compare.txt"); local all=$(ls "$IZZ_DEV/upstream/decanter/tests/d3d12/ref" | grep -c '\.bin$')
        verdict=$([ $crc -eq 0 ] && echo PASS || echo FAIL); detail="$pass/$all reference outputs match"
    else
        local line=$(grep -h '^IZZ_RESULT' "$d/stdout.log" "$d/stderr.log" | head -1)
        verdict=$(echo "$line" | awk '{print $3}'); [ -z "$verdict" ] && verdict=NO_RESULT
        detail=$(echo "$line" | cut -d' ' -f4-)
    fi
    [ "$policy" = VIOLATION ] && verdict=FAIL
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$name" "$verdict" "$rc" "$secs" "$policy" "$detail" | tee -a "$summary"
}

# decanter suite, one process per case (tests/d3d12/decanter_suite/isolated.c)
run_iso() {
    local d="$OUT/d12t_iso"; mkdir -p "$d"; cp "$IZZ_DEV/build/d12t/d12t_iso.exe" "$d/"
    local cases=$(grep -oE 'C\(t_[a-z0-9_]+\)' "$IZZ_ROOT/tests/d3d12/decanter_suite/isolated.c" | sed 's/C(//;s/)//')
    : > "$d/cases.tsv"
    for c in $cases; do
        ( cd "$d" && PORT_CHILD_STDIO=1 DYLD_PRINT_LIBRARIES=1 "$RUNNER" --pe "$d/d12t_iso.exe" --timeout-secs 60 -- "$c" \
            > "$c.stdout.log" 2> "$c.stderr.log" ); printf '%s\t%s\n' "$c" "$?" >> "$d/cases.tsv"
    done
    cat "$d"/*.stderr.log | grep -o 'dyld\[[0-9]*\]: <[^>]*> .*' | sed 's/.*> //' | sort -u > "$d/loaded_images.txt"
    local policy=OK; grep -vE "$BASELINE" "$d/loaded_images.txt" | grep -qE "$PROHIBITED" && policy=VIOLATION
    "$IZZ_DEV/venv/bin/python" "$IZZ_DEV/upstream/decanter/tests/d3d11/compare.py" \
        "$IZZ_DEV/upstream/decanter/tests/d3d12/ref" "$d" > "$d/compare.txt" 2>&1; local crc=$?
    local pass=$(grep -cE '^(PASS|ALLOWED) ' "$d/compare.txt"); local all=$(ls "$IZZ_DEV/upstream/decanter/tests/d3d12/ref" | grep -c '\.bin$')
    local verdict=$([ $crc -eq 0 ] && echo PASS || echo FAIL); [ $policy = VIOLATION ] && verdict=FAIL
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' d12t_iso "$verdict" - - "$policy" "$pass/$all reference outputs match" | tee -a "$summary"
}

for t in "${tests[@]}"; do
    case $t in
        01_clear) run_one 01_clear "$T/01_clear.exe" ;;
        02_triangle) run_one 02_triangle "$T/02_triangle.exe" "$T/triangle_vs.dxil" "$T/triangle_ps.dxil" ;;
        d12t) run_one d12t "$IZZ_DEV/build/d12t/d12t.exe" ;;
        d12t_iso) run_iso ;;
        *) echo "unknown test $t" ;;
    esac
done
echo "results: $OUT"
