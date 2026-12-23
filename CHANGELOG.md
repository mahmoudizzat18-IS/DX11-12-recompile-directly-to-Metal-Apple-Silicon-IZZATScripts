# Changelog

## 2026-12-23

### Added
- `tools/macapp/build_app.sh`: self-contained Mac app (game, runtime, saves and caches in one bundle) with a native
  launcher and the game's icon. Tested with NSUNSC: six launches, longest about 11 minutes, clean exits.
- `tools/run_d3d11_tests.sh` builds and runs the D3D11 tests. `REQUIREMENTS.md`, `LICENSES.md`.
- `tools/bootstrap.sh`: checks prerequisites first, can run again without redoing finished steps, clones only the
  repositories the build needs, builds `dxil-metald`, and accepts `IZZ_DEV` to work without the disk image.

## 2026-12-21 — Session 3

### Performance
- NSUNSC fights 31 → 60 fps (game cap) at 2560x1440 high, measured: early submit at render-target changes
  (patch 0019; GPU idled while the CPU recorded the frame) and fine-grained barriers back on by default
  (GPU 23 → 11 ms per frame).
- Patch 0018: `InternetGetConnectedState` cached (a game thread kept a core busy).

### Fixed
- Ultimate-jutsu whole-screen black flash with fine-grained barriers (patch 0020): no read->write barrier before
  clears / render-target binds of a texture just sampled. Test `tests/d3d11/10_mask_chain`.
- `izz run` refuses to launch without Apple's Metal Toolchain (removed by the Xcode 27.3 update).

### Tried, not kept
- `IZZ_EVENT_FRAME_LAG=1` (CPU one frame ahead): slower (28 fps); left opt-in, off.

## 2026-12-20 — Session 2

### Fixed
- Visual flicker in NSUNSC (kunai, chakra balls, hair outlines, glare): Metal 4 has no automatic hazard
  tracking and ASPF's fine-grained barrier optimizations raced. `izz run` now defaults to
  `AW2_LEGACY_BARRIERS=1` (user-confirmed in game). Patch 0013 disables split-stage sync for D3D11.
- Memory leak, ~35 MB/s (patch 0016): D3D11 commands ran on game threads that never drain an autorelease
  pool, so ~10 M Metal encoders were never freed. Pools around command execution, draws, dispatch, flush
  and present.
- Memory leak, ~7 MB/s (patch 0017): the native recording lookup (`objc_getAssociatedObject` on an atomic
  association) autoreleased a reference on every GetData poll, so per-command-buffer plans (~1 MB) leaked;
  each game thread's 2 MB signal stack was never unmapped.

### Performance
- Patch 0016: whole-buffer `UpdateSubresource` of small, never-GPU-written buffers is renamed onto an
  upload-ring slice instead of barrier + copy + barrier, which had split render passes (~500 per frame).
  Fights 23 → 31 fps median (measured). `IZZ_UPDATE_RENAME=0` reverts.
- Patch 0017: `GetData` no longer blocks the CPU until the GPU finishes (D3D11 returns `S_FALSE`).
  `IZZ_GETDATA_BLOCK=1` reverts. Not yet measured in game.

### Added
- Frame trace (F10) saves shaders and per-pass render-target/depth snapshots; `tools/dxbcdis`,
  `tools/snapview/snap2png.py`.
- `IZZ_PERF_LOG` per-frame CSV and FPS summary at the end of `izz run`; D3D11 pass timing / encoder stats.
- Tests: `tests/d3d11/06_depth_roundtrip` (depth write→read race), `07_snapshot`, `08_cb_update`
  (per-draw constant buffer updates), `09_leak` (memory soak with optional event-query polling).

## 2026-12-19 — Session 1

### Added
- Workspace on the external drive with an APFS sparse image (`dev.sparsebundle` → `/Volumes/IZZDEV`) for builds.
- Pinned clones of 8 upstream repositories (`UPSTREAM_LOCK.json`).
- Toolchains inside the image: Rust 1.100.1, zig 0.17.1, DXC 1.11 (built from source), Python 3.12 venv.
- `tests/d3d12/01_clear`, `tests/d3d12/02_triangle` with shared harness `tests/d3d12/common/d3d12_test.h`.
- `tests/d3d12/decanter_suite/`: entry shim and per-process driver for decanter's Windows-reference suite.
- `tools/env.sh`, `tools/bootstrap.sh`, `tools/build_tests.sh`, `tools/run_d3d12_tests.sh` (with runtime
  prohibited-library audit), `tools/verify_native.sh`.
- `patches/apple-silicon-port-factory/0001`: order back-to-back CopyBufferRegion blits.
- Documents: REPOSITORY_ANALYSIS, COMPATIBILITY_MATRIX, LICENSE_ANALYSIS, ARCHITECTURE, BUILD_PLAN,
  PROJECT_STATUS, TASKS, KNOWN_ISSUES, TEST_RESULTS, BENCHMARKS, NEXT_STEPS.

- `tools/izz` (`analyze`, `run`): read-only game intake and sandboxed native launch with shadow copy,
  change detection, untrusted-binary refusal and runtime library audit. `README.md`.

- ASPF patch 0002: `SteamGameServer_RunCallbacks` export; `PORT_STEAM_REQUIRE_NATIVE=1` (always set by
  `izz run`) makes Steam initialization go through the real Steam for Mac client only.
- `izz run`: requires Steam for Mac running for Steam games; `--` now separates game arguments (fixes options
  after the folder being swallowed).

- ASPF patch 0003: vertex inputs named `SV_*` without a system value are matched to the input layout (as on
  Windows); DXBC sampler LOD bias/anisotropy is refused only for float16/packed images, not ordinary formats
  (the DXBC hardware path already applies the bias in-shader). packed_filter GPU tests: 5 passed, 0 failed.
- NARUTO X BORUTO renders its first screen natively on Metal.

### Fixed
- Upstream ASPF: CopyBufferRegion ordering (decanter `copy`, `copy_resource` now match Windows). First version
  regressed an ASPF test; replaced by a precise version that passes it.
