#!/bin/bash
# Static verification of a native macOS binary or .app bundle against the project's runtime policy:
#   - every Mach-O is arm64 only (no x86_64 slice => cannot run under Rosetta)
#   - no linked library from the prohibited set (MoltenVK, Vulkan loader, Wine, D3DMetal, DXVK, vkd3d)
#   - code signature verifies (for .app bundles)
# Static checks are necessary but not sufficient: pair with the runtime image audit in run_d3d12_tests.sh.
# usage: tools/verify_native.sh <binary-or-App.app>
set -uo pipefail
target=${1:?usage: verify_native.sh <binary-or-App.app>}
PROHIBITED='MoltenVK|libvulkan|vulkan-1|[Ww]ine|D3DMetal|libd3dshared|dxvk|vkd3d'
fail=0
if [ -d "$target" ]; then files=$(find "$target" -type f -perm -u+x -o -type f -name '*.dylib'); else files=$target; fi
for f in $files; do
    file -b "$f" | grep -q 'Mach-O' || continue
    archs=$(lipo -archs "$f" 2>/dev/null)
    linked=$(otool -L "$f" | tail -n +2 | awk '{print $1}')
    bad=$(echo "$linked" | grep -E "$PROHIBITED")
    st=OK
    [ "$archs" != arm64 ] && [ "$archs" != arm64e ] && { st=FAIL; echo "  arch: $archs (must be arm64 only)"; }
    [ -n "$bad" ] && { st=FAIL; echo "  prohibited link: $bad"; }
    [ $st = FAIL ] && fail=1
    printf '%-4s %s [%s]\n' "$st" "$f" "$archs"
done
if [ -d "$target" ] && [[ "$target" == *.app ]]; then
    if codesign --verify --deep --strict "$target" 2>&1; then echo "OK   codesign --verify"; else echo "FAIL codesign --verify"; fail=1; fi
fi
exit $fail
