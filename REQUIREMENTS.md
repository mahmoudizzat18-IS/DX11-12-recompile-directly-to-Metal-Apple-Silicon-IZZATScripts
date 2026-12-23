# Requirements

## Your Mac

| | Needed | Tested with |
|---|---|---|
| Processor | Apple Silicon | M4 Max (14 CPU / 32 GPU cores), 36 GB memory |
| macOS | A version with Metal 4 (macOS 26 or later) | 27.2.1 |
| Free disk space | About 15 GB for the tools and builds. More for the game: `build_app.sh` makes a second full copy of it. | External drive |

Only the machine in the last column has been tested.

## Install these yourself

| Tool | How | Tested version |
|---|---|---|
| Xcode (the full app) | App Store or [developer.apple.com](https://developer.apple.com/xcode/) | 27.3 |
| Apple's Metal Toolchain | `xcodebuild -downloadComponent MetalToolchain` (an Xcode update can remove it; run it again if so) | 27.3 |
| CMake, Ninja, uv | `brew install cmake ninja uv` ([Homebrew](https://brew.sh)) | current |
| Steam for Mac | [store.steampowered.com](https://store.steampowered.com/about/), signed in to the account that owns the game. Only for games that use Steam. | current |

## Installed for you by `tools/bootstrap.sh`

These go into the tool's own disk image, not into your system.

| Tool | Version | Used for |
|---|---|---|
| Rust | current stable (tested 1.100.1) | building the runtime |
| Zig | 0.17.1, checksum verified | building the Windows test programs |
| DirectX Shader Compiler | built from Microsoft's source | compiling the D3D12 test shaders |
| Python 3.12 with numpy, capstone, pefile, unicorn, lief | current | `izz` and the test tools |
| apple-silicon-port-factory | commit in [UPSTREAM_LOCK.json](UPSTREAM_LOCK.json), plus our 20 patches | the runtime |
| decanter | commit in UPSTREAM_LOCK.json | D3D12 results recorded on real Windows |

## Optional

- **Apple Metal Shader Converter**, from [developer.apple.com](https://developer.apple.com/metal/shader-converter/).
  `izz run` uses it if it is installed; otherwise it uses the runtime's own compiler. All our game results are
  from the runtime's own compiler (`--shader-compiler native`).
- **`d3dcompiler_47.dll` (x64)**, for most of the D3D11 tests. It belongs to Microsoft, so it is not included.

## The game

Your own legally obtained Windows copy. 64-bit, Direct3D 11 or 12. No game files are included here.
