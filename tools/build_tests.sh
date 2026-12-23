#!/bin/bash
# Builds the D3D12 conformance executables (Windows PE32+ x86-64) and their DXIL shaders.
set -euo pipefail
. "$(dirname "$0")/env.sh"
DXC=$IZZ_DEV/third_party/dxc-build/bin/dxc
T=$IZZ_DEV/build/tests; mkdir -p $T
cc_win() { zig cc -target x86_64-windows-gnu "$@"; }

cc_win -O2 -o $T/01_clear.exe "$IZZ_ROOT/tests/d3d12/01_clear/main.c" -ld3d12 -ldxgi
cc_win -O2 -o $T/02_triangle.exe "$IZZ_ROOT/tests/d3d12/02_triangle/main.c" -ld3d12 -ldxgi
$DXC -nologo -T vs_6_0 -E VSMain -Fo $T/triangle_vs.dxil "$IZZ_ROOT/tests/d3d12/02_triangle/triangle.hlsl"
$DXC -nologo -T ps_6_0 -E PSMain -Fo $T/triangle_ps.dxil "$IZZ_ROOT/tests/d3d12/02_triangle/triangle.hlsl"

# decanter conformance suite (upstream source used unmodified)
B=$IZZ_DEV/build/d12t; S=$IZZ_DEV/upstream/decanter/tests/d3d12; mkdir -p $B
: > $B/shaders.h
while IFS=: read -r name prof; do
    [ -n "$name" ] || continue
    $DXC -nologo -T "$prof" -E "$name" -Fo "$B/$name.cso" "$S/shaders.hlsl"
    (cd $B && xxd -i "$name.cso") >> $B/shaders.h
done < $S/entries.txt
FLAGS=(-O1 -fno-inline -std=gnu11 -fno-builtin -fno-stack-protector -I$B -I$S)
LIBS=(-lkernel32 -luser32 -ld3d12 -ldxgi -ldxguid)
cc_win "${FLAGS[@]}" $S/d12t.c "$IZZ_ROOT/tests/d3d12/decanter_suite/entry_shim.c" -o $B/d12t.exe "${LIBS[@]}"
cc_win "${FLAGS[@]}" "$IZZ_ROOT/tests/d3d12/decanter_suite/isolated.c" -o $B/d12t_iso.exe "${LIBS[@]}"
echo "tests built in $T and $B"
