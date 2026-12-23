# IZZATscripts DX12 Metal Recompiler — Architecture

Status: Phase One/Two, 2026-12-19. This describes what exists and what is decided, not aspirations.

## Decision: one canonical runtime

After auditing eight repositories (listed in [UPSTREAM_LOCK.json](UPSTREAM_LOCK.json)), only
**apple-silicon-port-factory (ASPF)** has a native Direct3D 12 → Metal 4 implementation of real scope
(~240k lines in `crates/d3d12-metal`, ~240k in `crates/dxil-metal`) that does not route through Vulkan.
Every other D3D12 path is either Vulkan-based (wintomac default: vkd3d + MoltenVK), uses SPIR-V via
vkd3d-shader + SPIRV-Cross for shaders (decanter), is single-game (native-port, GPL-2.0), or is a smoke test
(x64-mac-recomp, wintomac's optional Metal path).

So the framework uses **ASPF as the single CPU + Win32 + graphics runtime**. We do not merge a second CPU
runtime or graphics backend. Other repositories contribute **verification assets and methods**, not runtime
code:

| Subsystem | Source of truth | Why |
|---|---|---|
| PE32+ loading, imports, relocations, TLS, SEH/FH4 | ASPF `pe-image`, `port-loader`, `win64-abi` | Integrated with its runtime |
| x86-64 → ARM64 | ASPF `x86-runtime`: interpreter, block JIT, relocatable `.aot` cache, signed static `.aot.o` objects linked into the app | Has an explicit fallback report (`PORT_AOT_STRICT=report`), which the brief requires |
| Win32 / NT runtime | ASPF `win32-rt` | Largest coverage; LGPL portions noted in [LICENSE_ANALYSIS.md](LICENSE_ANALYSIS.md) |
| D3D12 / DXGI → Metal 4, MetalFX, ray tracing | ASPF `d3d12-metal` | Only native implementation of this scope |
| DXIL → Metal | ASPF `dxil-metal`: Apple Metal Shader Converter (default) + its own DXIL→MSL translator | MSC permitted by the brief |
| D3D12 conformance against real Windows | decanter `tests/d3d12` (59 Windows-recorded outputs, MIT) + our `tests/d3d12/*` samples | Objective pixel/byte comparison |
| CPU differential testing method | decanter `recomp/harness.py` (Unicorn vs lifted code) | Method to port onto ASPF's AOT output |

## Layout

```
IZZATscripts-DX12-Metal/            exFAT external drive (git repo: docs, our sources, tests)
├── dev -> /Volumes/IZZDEV          APFS sparse image (dev.sparsebundle) holding heavy trees:
│   ├── upstream/<repo>             pinned clones (UPSTREAM_LOCK.json); never edited in place
│   ├── toolchains/                 rustup, cargo, zig
│   ├── third_party/                DXC source + build
│   ├── build/                      cargo target dir, test executables, outputs
│   ├── venv/                       Python (numpy, capstone, pefile, unicorn, lief)
│   └── logs/                       build and test logs
├── tools/                          env.sh, orchestration scripts
├── tests/d3d12/                    our D3D12 samples (C, built to PE32+ with zig) + decanter suite shim
└── *.md                            analysis, status and tracking documents
```

The APFS image exists because exFAT breaks builds: macOS writes `._*` AppleDouble files that build scripts
glob as source, and exFAT's 256 KiB clusters inflated the Rust toolchain from ~0.5 GB to 15 GB.

## Data flow for a game

```
Game dir (read-only) ──► analysis: hashes, PE scan, imports, D3D12 feature use, modified-file report
                    ──► ASPF port-runner (development)  or  static-AOT app build (performance/release)
                              │ x86-64: interpreter / JIT / AOT  ──► report residual fallback
                              │ Win32: win32-rt                    ──► report unresolved imports
                              │ D3D12: d3d12-metal (Metal 4)
                              │ DXIL:  MSC → metallib (cached)    ──► shader failure log, never blank shaders
                              ▼
                     Game.app ──► verification: file / lipo / otool -L / codesign + runtime image audit
```

## Prohibited-runtime policy

ASPF itself contains optional paths that the brief forbids for this project: MoltenVK (only `dlopen`ed when a
game imports `vulkan-1.dll`), Wine-derived code (ported source, not a Wine runtime), and WineD3D-compat modules.
Enforcement is **runtime evidence**, not trust:

1. Static: `otool -L` on every Mach-O in the bundle; reject MoltenVK, libvulkan, Wine, D3DMetal, Rosetta.
2. Runtime: list the images actually loaded by the running process and reject the same set.
3. A game that imports `vulkan-1.dll` is reported as out of scope rather than silently routed through MoltenVK.
4. `libmetalirconverter.dylib` must come from Apple's standalone Metal Shader Converter install, never from a
   D3DMetal/GPTK bundle.

## Build configurations

| Config | Contents |
|---|---|
| Development | `port-runner`, JIT allowed, traces, shader dumps, fallback reporting |
| Performance | signed static AOT app, persistent shader/pipeline caches, MetalFX, FPS/frame-time HUD |
| Protected release | performance build + licensing/integrity (Phase 14, after gameplay works) |
