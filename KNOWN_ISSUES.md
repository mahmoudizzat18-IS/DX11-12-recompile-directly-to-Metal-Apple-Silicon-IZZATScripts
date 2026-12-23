# Known issues

| # | Area | Issue | Evidence | Status |
|---|---|---|---|---|
| 1 | Shaders | Apple Metal Shader Converter not installed. ASPF's default shader pipeline fails (`CreateRootSignature` E_FAIL "shader pipeline unavailable"); 12+ ASPF unit tests fail. Workaround: `PORT_SHADER_COMPILER=native`. | TEST_RESULTS 2026-12-19 | Optional: install it from developer.apple.com |
| 3 | D3D12 | Bindless / SM 6.6 heap indexing: `t_bindless` → `buffer failed`, device removed `0x887A0001`. Affects unbounded_*, heap_*, sm66_*. | run 20261219-170440 | Open |
| 4 | D3D12 | ExecuteIndirect with root-constant arguments (`t_indirect_multi`): `buffer failed`, `gpso failed`, device removed. | same | Open |
| 5 | D3D12 | Texture views (`t_views`): device removed `0x887A0020`, `view texture failed`; int64_cs wrong. | same | Open |
| 6 | D3D12 | stencil, bundle, renderpass, device_extra, serialize produce no output (exit 3/57). | same | Open, not investigated |
| 7 | D3D12 | `wave_quad` compute PSO fails with the native compiler. | same | Retest with MSC |
| 8 | D3D12 | Back-to-back `CopyBufferRegion` to the same buffer were unordered. | byte 100: 55 vs 191 | **Fixed** by patch 0001 (precise: uses ASPF's per-resource `ib_blit_dst` hazard list; no barrier for unrelated copies) |
| 9 | Runtime | Guest stdout/stderr go to a boot log unless stderr is a TTY. | lib.rs:1180 | Worked around: `PORT_CHILD_STDIO=1` in the runner |
| 10 | Storage | exFAT workspace: `._*` files, huge clusters, custom mount points refused (`hdiutil attach -mountpoint` → Permission denied). | session log | Worked around: APFS image at `/Volumes/IZZDEV` |
| 12 | Tests | decanter suite cases share globals; isolated driver runs known producers first. A failing producer would cascade into its dependants. | isolated.c header | Accepted, documented |
| 13 | Tests | DXC on macOS cannot sign DXIL (no `dxil.dll`); containers are unsigned. Real Windows D3D12 would reject them; our backend does not check. | — | Note for Windows reference runs |
| 14 | Licensing | ASPF `win32-rt` contains LGPL-2.1+ Wine-derived code: relinking obligations conflict with a statically linked protected release build. | LICENSE_ANALYSIS.md | Decide before Phase 14 |
| 16 | Tests | A filtered ASPF test run (`d3d12-metal --lib -- disjoint_copy transitions:: copy`) hung >10 min in one test. | session 1 | Open: identify test, compare with upstream |
| 17 | Runtime | No read-only mount in ASPF; the guest's working directory is the game folder. | izz run test | Mitigated: `izz run` launches from a shadow copy |
| 18 | Policy | ASPF's builtin `steam_api64` has an offline shim that reports ownership without Steam (an ownership-check bypass). | steam_api64.rs header | Disabled for game runs via `PORT_STEAM_REQUIRE_NATIVE=1` (patch 0002) |
| 19 | Game | NARUTO X BORUTO is Direct3D 11, not 12: exercises ASPF's D3D11 → Metal path. | izz analyze | Noted |
| 20 | Game | One crash after ~7.5 min in run 20261219-201014 (host fault addr 0x340, guest nsunsc.exe+0x7637e0); a second instance was running at the time. | crash report in that run | Not reproduced |
| 21 | Perf | NARUTO fights 31 fps median at 2560x1440 high (GPU busy 22 ms; 60 fps needs < 16.7 ms). Full GPU barriers cost GPU time. | run 20261220-025308, BENCHMARKS.md | Fixed 2026-12-21: fights at the 60 fps cap (run 20261221-025255) with early submit (0019), read->write barriers (0020) and fine-grained barriers by default |
| 22 | Tooling | `DYLD_PRINT_LIBRARIES` leaks into Metal toolchain child processes and floods the log. | run logs | Open |
| 23 | Shaders | Native DXBC backend lacks indexable temp arrays (`dcl_indexableTemp`, opcode 0x69): device removed. NSUNSC does not use them. | test 07 first version | Open |
| 24 | Memory | Encoder leak (~35 MB/s) and GetData recording / thread-stack leak (~7 MB/s) in long NSUNSC sessions. | BENCHMARKS.md | Fixed: patches 0016, 0017 (verified: test 09 flat; game RSS flat at 4.7–4.8 GB, run 20261220-033146) |
| 25 | Debugging | Metal 4 GPU capture (Xcode) of the game did not work; F10 frame trace with pass snapshots is used instead. | session 2 | Workaround |
| 26 | Environment | Xcode 27.3 update removed the Metal Toolchain component: all shaders failed, game hung before first frame (run 20261221-012742). | xcodebuild -showComponent MetalToolchain | Fixed by `xcodebuild -downloadComponent MetalToolchain`; `izz run` now checks for it first |
| 27 | Game | NSUNSC at 5120x2880 is GPU-bound: about 30 fps in fights (GPU 32 ms). MSAA on/off makes no measurable difference. | BENCHMARKS.md | Open |
| 28 | Game | NSUNSC DLC is not working in our test setup: Steam was signed out and the DLC content files were not in the game folder. Not retested. | session 3 | Open |
| 29 | Game | NSUNSC online modes have not been tested. | - | Untested |
| 30 | Tests | D3D11 tests 03, 04 and 06-10 compile HLSL at run time and need a `d3dcompiler_47.dll`, which is Microsoft's and is not included. | tools/run_d3d11_tests.sh | By design |
