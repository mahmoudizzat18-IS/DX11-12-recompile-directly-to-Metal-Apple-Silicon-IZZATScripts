# License analysis

Status: Phase One, 2026-12-19. Licenses were read from each repository's own `LICENSE*` files at the commits
pinned in [UPSTREAM_LOCK.json](UPSTREAM_LOCK.json). This is an engineering summary, not legal advice.

## Per repository

| Repository | License | Can we link/copy code into IZZATscripts? | Conditions |
|---|---|---|---|
| apple-silicon-port-factory (ASPF) | `(MIT OR Apache-2.0) AND LGPL-2.1-or-later` | Yes | Original files: MIT or Apache-2.0. Files ported from Wine/ReactOS/vkd3d (mostly `crates/win32-rt/`, also DXBC parsing) stay LGPL-2.1+. Shipping a binary that statically links LGPL code requires letting users relink with a modified LGPL part (provide object files or the source of the whole work) and keeping notices. |
| decanter | MIT | Yes | Keep copyright notice. Its `tools/setup.sh` downloads Wine IDL headers (LGPL) and builds vkd3d-shader (LGPL) — we do not use those parts. |
| Recomp-Framework | MIT | Yes | Bundled third_party (DXMT, KosmicKrisp/Mesa, DXVK) carry their own licenses (zlib, MIT, zlib) and are prohibited at runtime anyway. |
| wintomac | MIT | Yes | `THIRD_PARTY_NOTICES.md` lists vendored files with their own terms. |
| DOOM-Eternal-Recomp | MIT | Yes (reference) | Game-specific; used as design reference. |
| x64-mac-recomp | MIT | Yes | Bundles Capstone (BSD-3). |
| native-port | **GPL-2.0** | **Reference only** | Copying code would make the combined work GPL-2.0-only, which is incompatible with Apache-2.0 parts of ASPF. Do not copy code. |
| MacBeth | **GPL-3.0** | **Reference only** | Same reasoning; GPL-3.0 would also bind the protected release build (anti-tamper/licensing conflicts with GPL's installation-information terms). Do not copy code. |

## Consequences for the framework

1. **Our own code** is licensed MIT OR Apache-2.0 to stay compatible with ASPF's original code and with the
   MIT repositories.
2. **ASPF's LGPL portions** are acceptable for development builds. For the **Protected Release Build**
   (Phase 14 in the brief) LGPL relinking rights conflict with static linking into an encrypted,
   integrity-checked executable. Before production, either (a) ship LGPL code as a separate, replaceable dylib
   excluded from integrity checks, or (b) replace the LGPL-derived Win32 modules the game actually uses with
   clean-room implementations. Decide once the game's real import set is known (only the imported subset matters).
3. **GPL repositories** (native-port, MacBeth) are read for ideas only. No file, function or table is copied.
4. **Apple Metal Shader Converter** (`libmetalirconverter.dylib`) is proprietary and not redistributable by us.
   Development machines install it from developer.apple.com. For shipped apps, use offline conversion at build
   time and ship only the generated `.metallib` files plus Apple's header-only runtime
   (`metal_irconverter_runtime.h`), which Apple's license allows; re-check the license text when installing it.
5. **DXC** (Microsoft DirectXShaderCompiler) is University of Illinois/NCSA + MIT. Used as a build-time tool for
   test shaders only.
6. **Game content** (executables, DLLs, shaders, assets) is never committed. Everything derived from a user's
   game stays in git-ignored output directories.
