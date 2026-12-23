# DX11-12 recompile directly to Metal Apple Silicon IZZATScripts

Runs 64-bit Windows Direct3D 11 and 12 games on Apple Silicon Macs. The game's x86-64 code is recompiled to ARM64, and
its Direct3D calls and shaders go straight to Metal 4. It does not use Wine, CrossOver, Rosetta 2, MoltenVK, DXVK, VKD3D
or D3DMetal.

**Tested on NARUTO X BORUTO Ultimate Ninja STORM CONNECTIONS, PC version (DirectX 11).** It is the only game tested so far.

> Experimental. Bring your own legally obtained game: no game files are included, and this tool does not bypass DRM,
> anti-cheat or ownership checks.

## What this is

The runtime is [apple-silicon-port-factory](https://github.com/mweinbach/apple-silicon-port-factory) (ASPF) by mweinbach
and contributors. It does the CPU translation, the Windows functions and Direct3D on Metal. This repository adds:

- **20 patches** to ASPF: rendering fixes, memory leak fixes and the speed work behind the results below.
- **`izz`**, a tool that checks a game folder and launches the game from a working copy, so your install is not changed.
- **A Mac app builder** that puts a game and the runtime into one double-click app.
- **Tests** for D3D11 and D3D12, plus tools for finding rendering problems.

## Results

NARUTO X BORUTO Ultimate Ninja STORM CONNECTIONS on a Mac Studio (M4 Max, 32 GPU cores), high settings, macOS 27.2.1:

| Resolution | Fights, median | Slowest 5% of frames | GPU time per frame |
|---|---|---|---|
| 2560x1440 | **60 fps** (the game's own limit) | 56 fps or lower | 10.9 ms |
| 5120x2880 | 30 fps | 24 fps or lower | 32.1 ms |

| Tested | Result |
|---|---|
| Boot, menus, fights, ultimate jutsu | Works; no visual problems seen in the last test |
| Saves and graphics settings | Works |
| Memory | Steady at 4.7-4.8 GB in an 8-minute session |
| As a Mac app | Works; longest session about 11 minutes |
| DLC | Not working in our setup ([known issue 28](KNOWN_ISSUES.md)) |
| Online modes | Not tested |

**Direct3D 12:** no DX12 game has been tested. In a conformance suite recorded on real Windows, 37 of 59 results match.

How these were measured, and every run: [BENCHMARKS.md](BENCHMARKS.md).

## Requirements

- An Apple Silicon Mac with macOS 26 or later (tested only on 27.2.1)
- Full Xcode and Apple's Metal Toolchain
- CMake, Ninja and uv
- About 15 GB free, plus space for the game
- Steam for Mac, signed in, if the game uses Steam

Versions and details: [REQUIREMENTS.md](REQUIREMENTS.md).

## Setup

**1. Install the tools.** Install Xcode first and open it once, then:

```bash
xcodebuild -downloadComponent MetalToolchain
brew install cmake ninja uv
```

**2. Download this repository.**

```bash
git clone https://github.com/mahmoudizzat18-IS/DX11-12-recompile-directly-to-Metal-Apple-Silicon-IZZATScripts.git
cd DX11-12-recompile-directly-to-Metal-Apple-Silicon-IZZATScripts
```

**3. Build everything.** This downloads the runtime, applies the patches and builds it. If it stops, run it again; it
continues where it left off. Building took about 30 minutes on an M4 Max, plus the downloads.

```bash
tools/bootstrap.sh
```

It works inside a disk image (`dev.sparsebundle`, mounted at `/Volumes/IZZDEV`), so it also works from an exFAT drive.
To use a folder on an APFS disk instead, run `export IZZ_DEV=/path/to/folder` before this and every later command.

**4. Check your game folder.** This only reads it. It reports DRM, anti-cheat, modified files and missing functions.

```bash
tools/izz analyze "/path/to/Game"
```

**5. Play.** Open Steam and sign in first if the game uses it. Quit with Cmd+Q.

```bash
tools/izz run "/path/to/Game" --shader-compiler native --timeout 7200
```

`--timeout` is in seconds and defaults to 300, after which the game is closed. At the end you get the measured frame rate.

**6. Optional: make a Mac app.** Do this after step 5, so the app starts with the caches already built.

```bash
tools/macapp/build_app.sh "/path/to/Game" Game.exe "Game Name"
```

The app appears in `dist/`. It contains a full copy of the game, so keep it for yourself and do not share it. If macOS asks
whether it may use files on a removable volume, click Allow.

## Options

| `izz run` option | What it does |
|---|---|
| `--exe NAME` | Choose the program to start |
| `--shader-compiler native` or `msc` | The runtime's own compiler, or Apple's Metal Shader Converter |
| `--trace` | Log every Windows call (slow) |
| `-- ARGS` | Pass arguments to the game |

- **Frame rate display:** Apple's Metal HUD is always on.
- **Graphics settings:** games with a `config.ini` get an editable copy in `SaveData/Graphics.ini` in the game folder.
- **F10 in game:** saves a trace of the next frames, for finding rendering bugs.
- **Flicker?** Put `AW2_LEGACY_BARRIERS=1` before the command. It is slower but safer. If that fixes it, please open an issue.

`izz run` refuses folders that contain crack, emulator or proxy DLLs, and games that need kernel anti-cheat.

## Tests

```bash
PORT_SHADER_COMPILER=native tools/run_d3d12_tests.sh 01_clear 02_triangle d12t_iso
D3DCOMPILER=/path/to/d3dcompiler_47.dll tools/run_d3d11_tests.sh
```

`d12t_iso` reports FAIL with 37/59; that is the current state, not a setup problem.

## More

[Architecture](ARCHITECTURE.md) · [Known issues](KNOWN_ISSUES.md) · [Changelog](CHANGELOG.md) · [Licences](LICENSES.md)

Our own code is MIT or Apache-2.0. The patches follow ASPF's licence, which includes LGPL-2.1 parts.

This project is not affiliated with or endorsed by Bandai Namco, CyberConnect2, Valve, Microsoft or Apple. All names and
trademarks belong to their owners.
