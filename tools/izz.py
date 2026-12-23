#!/usr/bin/env python3
"""izz — IZZATscripts game intake and launch tool.

  izz analyze <game_dir> [--exe NAME] [--no-hash]
      Read-only. Inventories the game folder, hashes every PE file, parses imports/sections/signatures,
      flags modified or third-party binaries (crack/emulator files, unsigned steam_api, packers), DRM and
      anti-cheat indicators, graphics/middleware APIs, and asks ASPF port-runner (--no-run) which imports are
      unresolved. Writes analysis.json + REPORT.md under dev/build/games/<slug>/.

  izz run <game_dir> [--exe NAME] [--timeout S] [--max-frames N] [--shader-compiler auto|native|msc]
          [--allow-untrusted] [--trace] [-- game args...]
      Launches the game's x86-64 executable natively on Apple Silicon through ASPF (D3D12 -> Metal 4).
      All writes go to a sandbox on the dev image (virtual C:, logs, shader/PSO/AOT caches, crash dumps).
      The game runs from a shadow copy (small files copied, files >= 256 MiB symlinked) unless --in-place.
      The game folder is snapshotted before and after; any change is reported. Every dynamic library the
      process loads is audited against the prohibited set (MoltenVK, Vulkan, Wine, D3DMetal, DXVK, vkd3d).

Game files are never modified, copied into git, or uploaded anywhere.
"""
from __future__ import annotations

import argparse, datetime, hashlib, json, math, os, re, subprocess, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEV = Path(os.environ.get("IZZ_DEV", "/Volumes/IZZDEV"))
RUNNER = Path(os.environ.get("IZZ_RUNNER", DEV / "build/cargo-target/release/port-runner"))
GAMES = DEV / "build/games"
PROHIBITED = re.compile(r"MoltenVK|libvulkan|vulkan-1|[Ww]ine|D3DMetal|libd3dshared|dxvk|vkd3d|Rosetta")
BASELINE = {"/usr/lib/libRosetta.dylib"}  # libSystem dependency of every arm64 process on macOS 27
MSC_PATHS = [Path.home() / ".local/opt/metal-shaderconverter/lib/libmetalirconverter.dylib",
             Path("/usr/local/lib/libmetalirconverter.dylib"), Path("/opt/metal-shaderconverter/lib/libmetalirconverter.dylib")]
PE_EXT = {".exe", ".dll", ".sys", ".asi", ".node"}

# Indicators. Detection only: nothing here bypasses or removes protection.
CRACK_FILES = re.compile(r"(?i)(^|/)(steam_emu\.ini|steam_api(64)?\.cdx|codex\d*\.ini|cream_api\.ini|cpy\.ini|"
                         r"ali213\.ini|3dmgame\.(ini|dll)|valve\.ini|smartsteamemu|onlinefix|empress|"
                         r"steam_settings/|steam_interfaces\.txt|goldberg|nosteam|unsteam|winmm\.dll$|version\.dll$|"
                         r"dinput8\.dll$|dxgi\.dll$|d3d12\.dll$|steamclient(64)?\.dll$|.*\.rne$)")
ANTICHEAT = re.compile(r"(?i)(easyanticheat|battleye|beservice|bedaisy|vgk\.sys|vanguard|xigncode|nprotect|"
                       r"gameguard|mhyprot|ricochet|faceit|equ8|anticheatexpert)")
DRM_SECTIONS = {".bind": "Steam DRM stub (SteamStub)", ".arch": "possible Denuvo/Arxan section",
                ".xcode": "possible protector section", ".vmp0": "VMProtect", ".vmp1": "VMProtect",
                ".themida": "Themida", ".winlice": "WinLicense", ".enigma1": "Enigma Protector", "UPX0": "UPX packer"}
GFX_DLLS = {"d3d12.dll": "Direct3D 12", "dxgi.dll": "DXGI", "d3d11.dll": "Direct3D 11", "d3d9.dll": "Direct3D 9",
            "vulkan-1.dll": "Vulkan (out of scope: would need MoltenVK)", "opengl32.dll": "OpenGL",
            "dstorage.dll": "DirectStorage", "dstoragecore.dll": "DirectStorage",
            "nvngx_dlss.dll": "NVIDIA DLSS (unavailable on Mac)", "sl.interposer.dll": "NVIDIA Streamline",
            "amd_fidelityfx_dx12.dll": "AMD FSR", "libxess.dll": "Intel XeSS", "nvapi64.dll": "NVAPI",
            "amdxc64.dll": "AMD extensions", "xinput1_4.dll": "XInput", "xaudio2_9.dll": "XAudio2",
            "steam_api64.dll": "Steamworks", "eossdk-win64-shipping.dll": "Epic Online Services",
            "gameinput.dll": "GameInput", "dbghelp.dll": "DbgHelp", "bink2w64.dll": "Bink video",
            "oo2core_9_win64.dll": "Oodle", "galaxy64.dll": "GOG Galaxy"}


def slug_of(p: Path) -> str:
    return re.sub(r"[^A-Za-z0-9._-]+", "_", p.resolve().name) or "game"


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 22), b""):
            h.update(chunk)
    return h.hexdigest()


def entropy(data: bytes) -> float:
    if not data:
        return 0.0
    counts = [0] * 256
    for b in data:
        counts[b] += 1
    n = len(data)
    return -sum(c / n * math.log2(c / n) for c in counts if c)


def snapshot(game: Path) -> dict[str, list[int]]:
    """(size, mtime_ns) of every file: cheap change detection for multi-GB installs."""
    out = {}
    for dp, dns, fns in os.walk(game):
        dns[:] = [d for d in dns if not d.startswith("._") and not (Path(dp) == game and d == SAVE_DIR_NAME)]
        for fn in fns:
            if fn.startswith("._"):
                continue
            p = Path(dp) / fn
            try:
                st = p.stat()
            except OSError:
                continue
            out[str(p.relative_to(game))] = [st.st_size, st.st_mtime_ns]
    return out


def pe_info(path: Path, do_hash: bool) -> dict:
    import pefile
    info: dict = {"size": path.stat().st_size}
    if do_hash:
        info["sha256"] = sha256(path)
    try:
        pe = pefile.PE(str(path), fast_load=True)
    except Exception as e:  # not a PE or truncated
        info["error"] = f"not a valid PE: {e}"
        return info
    m = pe.FILE_HEADER.Machine
    info["machine"] = {0x8664: "x86-64", 0x14c: "x86 (32-bit, out of scope)", 0xaa64: "ARM64"}.get(m, hex(m))
    info["subsystem"] = {2: "GUI", 3: "console", 1: "native/driver"}.get(pe.OPTIONAL_HEADER.Subsystem, pe.OPTIONAL_HEADER.Subsystem)
    info["is_dll"] = bool(pe.FILE_HEADER.Characteristics & 0x2000)
    dd = pe.OPTIONAL_HEADER.DATA_DIRECTORY
    info["authenticode_signed"] = dd[4].Size > 0          # IMAGE_DIRECTORY_ENTRY_SECURITY present
    info["dotnet"] = len(dd) > 14 and dd[14].Size > 0      # CLR header
    info["has_tls"] = dd[9].Size > 0
    secs = []
    for s in pe.sections:
        name = s.Name.rstrip(b"\0").decode("latin-1")
        execu = bool(s.Characteristics & 0x20000000)
        sample = s.get_data()[: 4 << 20]
        secs.append({"name": name, "vsize": s.Misc_VirtualSize, "rawsize": s.SizeOfRawData,
                     "exec": execu, "entropy": round(entropy(sample), 3)})
    info["sections"] = secs
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"],
                                           pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT"],
                                           pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"]])
    imps: dict[str, int] = {}
    for attr in ("DIRECTORY_ENTRY_IMPORT", "DIRECTORY_ENTRY_DELAY_IMPORT"):
        for e in getattr(pe, attr, []) or []:
            dll = e.dll.decode("latin-1").lower()
            imps[dll] = imps.get(dll, 0) + len(e.imports)
    info["imports"] = imps
    exp = getattr(pe, "DIRECTORY_ENTRY_EXPORT", None)
    info["exports"] = len(exp.symbols) if exp else 0
    pe.close()
    return info


SAVE_DIR_NAME = "SaveData"  # game saves (Steam Cloud files) kept beside the real game, excluded from checks
SHADOW_LINK_MIN = 256 << 20  # files at least this big are linked, smaller ones copied


GRAPHICS_FILE = "Graphics.ini"  # user-editable copy of the game's config.ini, kept in SaveData beside the game


def sync_graphics_in(game: Path, shadow: Path) -> Path | None:
    """SaveData/Graphics.ini (edited by the user) -> shadow config.ini before launch; seeded on first use."""
    cfg = shadow / "config.ini"
    if not cfg.exists():
        return None
    user = game / SAVE_DIR_NAME / GRAPHICS_FILE
    user.parent.mkdir(exist_ok=True)
    if not user.exists():
        user.write_text("; Graphics settings for this game. Edit values, save, then launch with izz run.\n"
                        "; msaa: 0 = off, 1 = on. motionBlur/glare/fxaa: 0 = off, 1 = on. Changes made in the\n"
                        "; game's own options menu are written back here when the game exits.\n"
                        + cfg.read_text(errors="replace").replace("\r\n", "\n"))
    lines = [l for l in user.read_text(errors="replace").splitlines() if not l.lstrip().startswith(";")]
    cfg.write_text("\r\n".join(lines) + "\r\n")
    return user


def sync_graphics_out(shadow: Path, user: Path | None) -> None:
    """Game-written config.ini -> SaveData/Graphics.ini after the run (keeps in-game option changes)."""
    cfg = shadow / "config.ini"
    if user is None or not cfg.exists():
        return
    head = [l for l in user.read_text(errors="replace").splitlines() if l.lstrip().startswith(";")]
    user.write_text("\n".join(head + cfg.read_text(errors="replace").replace("\r\n", "\n").splitlines()) + "\n")


def build_shadow(game: Path, shadow: Path) -> dict:
    """Mirror the game folder onto the dev image so the guest can write freely (configs, logs, saves) without
    touching the original install. Small files are copied; large files, typically read-only asset archives, are
    symlinked. A copied file is refreshed only when the ORIGINAL changed since the last sync (recorded in
    .izz_sync.json), so files the game rewrites in the shadow (config.ini, settings) survive across launches."""
    import shutil
    manifest_path = shadow / ".izz_sync.json"
    try:
        manifest = json.loads(manifest_path.read_text())
    except (OSError, ValueError):
        manifest = {}
    copied = linked = kept = 0
    for dp, dns, fns in os.walk(game):
        dns[:] = [d for d in dns if not d.startswith("._") and not (Path(dp) == game and d == SAVE_DIR_NAME)]
        rel_dir = Path(dp).relative_to(game)
        (shadow / rel_dir).mkdir(parents=True, exist_ok=True)
        for fn in fns:
            if fn.startswith("._"):
                continue
            src = Path(dp) / fn
            dst = shadow / rel_dir / fn
            rel = str(rel_dir / fn)
            st = src.stat()
            if st.st_size >= SHADOW_LINK_MIN:
                if not dst.is_symlink():
                    if dst.exists():
                        dst.unlink()
                    dst.symlink_to(src)
                    linked += 1
                else:
                    kept += 1
                continue
            if dst.is_symlink():
                dst.unlink()
            sig = [st.st_size, st.st_mtime_ns]
            if dst.exists():
                prev = manifest.get(rel)
                if prev == sig:
                    kept += 1  # original unchanged: keep whatever the game wrote
                    continue
                if prev is None:
                    dstst = dst.stat()
                    if dstst.st_size == st.st_size and int(dstst.st_mtime) == int(st.st_mtime):
                        manifest[rel] = sig
                        kept += 1
                        continue
            shutil.copy2(src, dst)
            manifest[rel] = sig
            copied += 1
    manifest_path.write_text(json.dumps(manifest))
    return {"copied": copied, "linked": linked, "unchanged": kept}


def run_cmd(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def pick_exe(game: Path, pes: dict, want: str | None) -> str | None:
    if want:
        cands = [k for k in pes if Path(k).name.lower() == want.lower() or k.lower() == want.lower()]
        if not cands:
            sys.exit(f"--exe {want!r} not found in {game}")
        return cands[0]
    best, score = None, -1
    for rel, i in pes.items():
        if not rel.lower().endswith(".exe") or i.get("is_dll") or i.get("machine") != "x86-64":
            continue
        name = Path(rel).name.lower()
        if re.search(r"(crash|report|setup|unins|redist|launcher|helper|vc_?redist|dxsetup|easyanticheat|be_)", name):
            continue
        s = i["size"] + (1 << 40 if "d3d12.dll" in i.get("imports", {}) else 0) + (1 << 38 if "dxgi.dll" in i.get("imports", {}) else 0)
        if s > score:
            best, score = rel, s
    return best


def analyze(game: Path, exe: str | None, do_hash: bool, quiet=False) -> dict:
    game = game.resolve()
    if not game.is_dir():
        sys.exit(f"not a directory: {game}")
    out_dir = GAMES / slug_of(game)
    out_dir.mkdir(parents=True, exist_ok=True)
    t0 = time.time()
    total_files = total_bytes = 0
    pes: dict[str, dict] = {}
    crack_hits, ac_hits, archives = [], [], {}
    for dp, dns, fns in os.walk(game):
        dns[:] = [d for d in dns if not d.startswith("._")]
        for fn in fns:
            if fn.startswith("._"):
                continue
            p = Path(dp) / fn
            rel = str(p.relative_to(game))
            try:
                sz = p.stat().st_size
            except OSError:
                continue
            total_files += 1
            total_bytes += sz
            if CRACK_FILES.search(rel):
                crack_hits.append(rel)
            if ANTICHEAT.search(rel):
                ac_hits.append(rel)
            ext = p.suffix.lower()
            if ext in PE_EXT:
                if not quiet:
                    print(f"  PE {rel}", file=sys.stderr)
                pes[rel] = pe_info(p, do_hash)
            elif sz > 64 << 20:
                archives[ext or "(none)"] = archives.get(ext or "(none)", 0) + sz
    main = pick_exe(game, pes, exe)
    findings: list[dict] = []

    def add(sev, area, msg):
        findings.append({"severity": sev, "area": area, "message": msg})

    # third-party / modified binaries
    for rel in crack_hits:
        i = pes.get(rel)
        signed = i.get("authenticode_signed") if i else None
        name = Path(rel).name.lower()
        # proxy-DLL names are only suspicious when unsigned (Microsoft's own copies are signed)
        if name in {"winmm.dll", "version.dll", "dinput8.dll", "dxgi.dll", "d3d12.dll", "steamclient64.dll", "steamclient.dll"} and signed:
            continue
        add("untrusted", "modified-files", f"{rel}: matches crack/emulator/proxy-DLL pattern"
            + (" (unsigned PE)" if i and not signed else ""))
    for rel, i in pes.items():
        if Path(rel).name.lower() in {"steam_api64.dll", "steam_api.dll"} and not i.get("authenticode_signed"):
            add("untrusted", "modified-files", f"{rel}: unsigned Steamworks DLL (Valve's is Authenticode-signed): likely replaced")
    for rel in ac_hits:
        add("blocker", "anti-cheat", f"{rel}: anti-cheat component; kernel anti-cheat cannot run and is not bypassed")
    if main:
        mi = pes[main]
        if mi.get("machine") != "x86-64":
            add("blocker", "cpu", f"{main}: {mi.get('machine')} — only x86-64 is supported")
        if mi.get("dotnet"):
            add("warning", "cpu", f"{main}: .NET assembly; ASPF's native x86 path does not run IL")
        for s in mi.get("sections", []):
            if s["name"] in DRM_SECTIONS:
                add("drm", "protection", f"{main}: section {s['name']} — {DRM_SECTIONS[s['name']]}")
            if s["exec"] and s["entropy"] > 7.2 and s["rawsize"] > 1 << 20:
                add("drm", "protection", f"{main}: executable section {s['name']!r} entropy {s['entropy']} — packed/encrypted code; static recompilation cannot see the real instructions")
        if not mi.get("authenticode_signed"):
            add("info", "modified-files", f"{main}: main executable is not Authenticode-signed (common for patched or unpacked builds; also some legit builds)")
        if mi.get("has_tls"):
            add("info", "cpu", f"{main}: has TLS directory (TLS callbacks run before entry)")
    else:
        add("blocker", "cpu", "no x86-64 game executable found (use --exe)")

    # APIs across all game modules
    apis: dict[str, list[str]] = {}
    for rel, i in pes.items():
        for dll in i.get("imports", {}):
            if dll in GFX_DLLS:
                apis.setdefault(GFX_DLLS[dll], []).append(rel)
    if "Vulkan (out of scope: would need MoltenVK)" in apis and not any(k.startswith("Direct3D 12") for k in apis):
        add("blocker", "graphics", "game renders with Vulkan only; this project forbids MoltenVK")
    if main and "d3d12.dll" not in pes[main].get("imports", {}) and "dxgi.dll" not in pes[main].get("imports", {}):
        add("info", "graphics", f"{main} does not import d3d12/dxgi directly (may load it dynamically or from a DLL)")

    # ASPF import resolution
    aspf = None
    if main and RUNNER.exists():
        r = run_cmd([str(RUNNER), "--pe", str(game / main), "--no-run", "--json", "--drive-c", str(out_dir / "drive_c_probe")],
                    cwd=out_dir, env={**os.environ, "PORT_LOG_DIR": str(out_dir / "logs")}, timeout=600)
        try:
            aspf = json.loads(r.stdout[r.stdout.index("{"):])
        except Exception:
            aspf = {"error": "could not parse port-runner output", "stdout": r.stdout[-2000:], "stderr": r.stderr[-2000:]}
        d = (aspf or {}).get("data") or {}
        if d.get("unresolved_count"):
            add("warning", "win32", f"{d['unresolved_count']} imports unresolved by the native runtime: "
                + ", ".join(f"{k}({len(v) if isinstance(v, list) else v})" for k, v in list(d.get('unresolved_by_dll', {}).items())[:12]))
    elif not RUNNER.exists():
        add("warning", "tooling", f"port-runner not built at {RUNNER}")

    msc = next((str(p) for p in MSC_PATHS if p.exists()), None)
    if not msc:
        add("warning", "shaders", "Apple Metal Shader Converter not installed; runs will use ASPF's native DXIL->MSL compiler")

    result = {
        "schema": 1, "tool": "izz analyze", "date": datetime.datetime.now().isoformat(timespec="seconds"),
        "game_dir": str(game), "slug": slug_of(game), "main_exe": main,
        "files": total_files, "bytes": total_bytes, "large_data_by_ext": archives,
        "pe_files": pes, "apis": {k: sorted(set(v)) for k, v in apis.items()},
        "aspf_import_check": aspf, "metal_shader_converter": msc, "findings": findings,
        "elapsed_s": round(time.time() - t0, 1),
    }
    (out_dir / "analysis.json").write_text(json.dumps(result, indent=1))
    (out_dir / "REPORT.md").write_text(render_report(result))
    return result


def render_report(r: dict) -> str:
    sev_order = {"blocker": 0, "untrusted": 1, "drm": 2, "warning": 3, "info": 4}
    L = [f"# Game analysis: {r['slug']}", "", f"- Folder: `{r['game_dir']}` (read-only)", f"- Date: {r['date']}",
         f"- Files: {r['files']:,} ({r['bytes'] / 1e9:.1f} GB), PE modules: {len(r['pe_files'])}",
         f"- Main executable: `{r['main_exe']}`"]
    if r["main_exe"]:
        mi = r["pe_files"][r["main_exe"]]
        L += [f"  - {mi.get('machine')}, {mi.get('subsystem')}, {mi['size'] / 1e6:.1f} MB, signed: {mi.get('authenticode_signed')}",
              f"  - sha256 `{mi.get('sha256', 'not computed')}`"]
    d = (r.get("aspf_import_check") or {}).get("data") or {}
    if d:
        L.append(f"- Native runtime import check: {d.get('total_modules')} modules, unresolved imports: **{d.get('unresolved_count')}**")
    L.append(f"- Metal Shader Converter: {r['metal_shader_converter'] or 'not installed (native compiler will be used)'}")
    L += ["", "## Findings", ""]
    if not r["findings"]:
        L.append("None.")
    for f in sorted(r["findings"], key=lambda f: sev_order.get(f["severity"], 9)):
        L.append(f"- **{f['severity'].upper()}** [{f['area']}] {f['message']}")
    L += ["", "## APIs and middleware", ""]
    for k, v in sorted(r["apis"].items()):
        L.append(f"- {k}: {', '.join('`' + x + '`' for x in v[:6])}{' …' if len(v) > 6 else ''}")
    L += ["", "## PE modules", "", "| Module | Arch | MB | Signed | Imports from |", "|---|---|---|---|---|"]
    for rel, i in sorted(r["pe_files"].items()):
        L.append(f"| `{rel}` | {i.get('machine', '?')} | {i['size'] / 1e6:.1f} | {i.get('authenticode_signed')} | {len(i.get('imports', {}))} DLLs |")
    return "\n".join(L) + "\n"


def run(game: Path, a) -> int:
    game = game.resolve()
    if not RUNNER.exists():
        sys.exit(f"port-runner not built: {RUNNER}  (run tools/bootstrap.sh)")
    gdir = GAMES / slug_of(game)
    ana_path = gdir / "analysis.json"
    if a.reanalyze or not ana_path.exists():
        print("analysing (read-only)…", file=sys.stderr)
        ana = analyze(game, a.exe, do_hash=True, quiet=True)
    else:
        ana = json.loads(ana_path.read_text())
    exe = a.exe and pick_exe(game, ana["pe_files"], a.exe) or ana["main_exe"]
    if not exe:
        sys.exit("no executable selected; pass --exe")
    blockers = [f for f in ana["findings"] if f["severity"] == "blocker"]
    untrusted = [f for f in ana["findings"] if f["severity"] == "untrusted"]
    for f in blockers:
        print(f"BLOCKER: {f['message']}", file=sys.stderr)
    if blockers and not a.force:
        return 3
    if untrusted and not a.allow_untrusted:
        print("Refusing to execute: the folder contains modified or third-party binaries that would run inside the "
              "process:", file=sys.stderr)
        for f in untrusted:
            print(f"  - {f['message']}", file=sys.stderr)
        print("Review them (see REPORT.md). Re-run with --allow-untrusted only if you trust them.", file=sys.stderr)
        return 4
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    rd = gdir / "runs" / stamp
    for sub in ("logs", "crash"):
        (rd / sub).mkdir(parents=True, exist_ok=True)
    # One persistent virtual C: per game, so saves and settings written under C:\Users carry across launches.
    drive_c = gdir / "drive_c"
    drive_c.mkdir(parents=True, exist_ok=True)
    saves = gdir / "saves"
    saves.mkdir(parents=True, exist_ok=True)
    caches = gdir / "cache"
    for sub in ("shaders", "pso", "aot"):
        (caches / sub).mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env.update({"PORT_CHILD_STDIO": "1", "DYLD_PRINT_LIBRARIES": "1", "PORT_LOG_DIR": str(rd / "logs"),
                "PORT_CRASH_DIR": str(rd / "crash"), "PORT_SHADER_CACHE": str(caches / "shaders"),
                "PORT_PSO_CACHE": str(caches / "pso"), "PORT_AOT_DIR": str(caches / "aot"),
                "PORT_AOT_STRICT": "report", "RUST_BACKTRACE": "1",
                # Steam ownership is checked by the real Steam for Mac client; ASPF's offline shim is disabled.
                "PORT_STEAM_REQUIRE_NATIVE": "1",
                # ASPF suppresses focus-stealing when launched from a Claude Code terminal (CLAUDECODE=1);
                # a game launch should come to the front.
                "AW2_ACTIVATE": "1",
                # Steam Cloud saves are written as plain files beside the real game (not in the copy, not on C:).
                "PORT_STEAM_LOCAL_SAVES": str(game / SAVE_DIR_NAME),
                # Apple's Metal Performance HUD (FPS, frame time, GPU time) on every run.
                "MTL_HUD_ENABLED": "1",
                # Frame trace: F10 in game (or `izz capture`) logs the next frame's draws to captures/<run>/.
                "IZZ_FRAME_TRACE": str(gdir / "captures" / stamp),
                # Per-frame CSV (frame time, GPU busy time, draws) summarized after the run.
                "IZZ_PERF_LOG": str(rd / "perf.csv")})
    # Fine-grained GPU barriers (fast path). The races they had in NSUNSC are fixed in the runtime: depth
    # write->read (patch 0013), per-draw constant buffers (0016), read->write before clears / render-target binds
    # (0020, ultimate-jutsu black flash). Confirmed in game 2026-12-21: fights 60 fps, GPU ~11 ms, no flicker.
    # Full legacy barriers cost ~10 ms of GPU per frame; AW2_LEGACY_BARRIERS=1 brings them back for comparison.
    env.setdefault("AW2_LEGACY_BARRIERS", os.environ.get("AW2_LEGACY_BARRIERS", "0"))
    (gdir / "captures" / stamp).mkdir(parents=True, exist_ok=True)
    uses_steam = any(Path(k).name.lower() in {"steam_api64.dll", "steam_api.dll"} for k in ana["pe_files"])
    if uses_steam and subprocess.run(["pgrep", "-x", "steam_osx"], capture_output=True).returncode != 0:
        print("This game uses Steam. Start Steam for Mac and log in with the account that owns the game, then run "
              "again (ownership is checked by the real Steam client).", file=sys.stderr)
        return 5
    msc = ana.get("metal_shader_converter") or next((str(p) for p in MSC_PATHS if p.exists()), None)
    comp = a.shader_compiler
    if comp == "auto":
        comp = "msc" if msc else "native"
    if comp == "native":
        env["PORT_SHADER_COMPILER"] = "native"
    elif not msc:
        sys.exit("--shader-compiler msc requested but Metal Shader Converter is not installed")
    launch_root = game
    if not a.in_place:
        shadow = gdir / "shadow"
        print("preparing shadow copy of the game folder on the dev image…", file=sys.stderr)
        st = build_shadow(game, shadow)
        print(f"  shadow: {st['copied']} copied, {st['linked']} large files linked, {st['unchanged']} unchanged", file=sys.stderr)
        launch_root = shadow
    cmd = [str(RUNNER), "--pe", str(launch_root / exe), "--drive-c", str(drive_c), "--json",
           "--timeout-secs", str(a.timeout)]
    if a.max_frames:
        cmd += ["--max-frames", str(a.max_frames)]
    if a.trace:
        cmd += ["--trace"]
    if a.game_args:
        cmd += ["--"] + a.game_args
    (rd / "command.txt").write_text(" ".join(cmd) + "\n")
    graphics = None if a.in_place else sync_graphics_in(game, shadow)
    if graphics:
        print(f"graphics settings: {graphics}", file=sys.stderr)
    print(f"snapshotting game folder…", file=sys.stderr)
    before = snapshot(game)
    # Shaders are built with Apple's metallib; Xcode updates can remove the Metal Toolchain component, after which
    # every shader fails and the game hangs before drawing anything.
    if subprocess.run(["xcrun", "--sdk", "macosx", "--find", "metallib"], capture_output=True).returncode != 0:
        print("error: Apple's Metal Toolchain is missing (an Xcode update can remove it).\n"
              "       install it with:  xcodebuild -downloadComponent MetalToolchain", file=sys.stderr)
        return 2
    print(f"launching {exe}  (shader compiler: {comp}, timeout {a.timeout}s)\n  logs: {rd}", file=sys.stderr)
    t0 = time.time()
    with open(rd / "stdout.log", "w") as so, open(rd / "stderr.log", "w") as se:
        p = subprocess.run(cmd, cwd=rd, env=env, stdout=so, stderr=se)
    wall = round(time.time() - t0, 2)
    if graphics:
        sync_graphics_out(shadow, graphics)
    perf_summary(rd / "perf.csv")
    after = snapshot(game)
    changed = sorted(k for k in set(before) | set(after) if before.get(k) != after.get(k))
    images = set()
    for line in open(rd / "stderr.log", errors="replace"):
        m = re.match(r"dyld\[\d+\]: <[^>]*> (.*)", line)
        if m:
            images.add(m.group(1).strip())
    (rd / "loaded_images.txt").write_text("\n".join(sorted(images)) + "\n")
    bad = sorted(i for i in images if PROHIBITED.search(i) and i not in BASELINE)
    js = {}
    txt = (rd / "stdout.log").read_text(errors="replace")
    if "{" in txt:
        try:
            js = json.loads(txt[txt.rindex('\n{') + 1:] if '\n{' in txt else txt[txt.index("{"):])
        except Exception:
            js = {}
    data = js.get("data") or {}
    summary = {"exe": exe, "launched_from": str(launch_root), "exit_code": p.returncode, "wall_s": wall, "shader_compiler": comp,
               "stop_reason": data.get("stop_reason"), "frames_presented": data.get("frames_presented"),
               "guest_exit_code": data.get("guest_exit_code"), "policy": "VIOLATION" if bad else "OK",
               "prohibited_images": bad, "game_files_changed": changed[:200], "game_files_changed_count": len(changed),
               "run_dir": str(rd)}
    (rd / "summary.json").write_text(json.dumps(summary, indent=1))
    print(json.dumps(summary, indent=1))
    if changed:
        print(f"WARNING: {len(changed)} file(s) in the game folder changed during the run (see summary.json)", file=sys.stderr)
    return 0 if (p.returncode == 0 and not bad) else 1


def main():
    ap = argparse.ArgumentParser(prog="izz", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="cmd", required=True)
    a1 = sp.add_parser("analyze", help="read-only game intake")
    a1.add_argument("game_dir", type=Path)
    a1.add_argument("--exe")
    a1.add_argument("--no-hash", action="store_true", help="skip SHA-256 of PE files")
    a2 = sp.add_parser("run", help="launch through the native Metal runtime")
    a2.add_argument("game_dir", type=Path)
    a2.add_argument("--exe")
    a2.add_argument("--timeout", type=int, default=300)
    a2.add_argument("--max-frames", type=int)
    a2.add_argument("--shader-compiler", choices=["auto", "native", "msc"], default="auto")
    a2.add_argument("--allow-untrusted", action="store_true", help="run even if crack/emulator/proxy DLLs are present")
    a2.add_argument("--force", action="store_true", help="run despite blockers (diagnostics only)")
    a2.add_argument("--reanalyze", action="store_true")
    a2.add_argument("--trace", action="store_true", help="log every Win32 call (slow)")
    a2.add_argument("--in-place", action="store_true", help="run from the original folder (guest writes land there)")
    a3 = sp.add_parser("capture", help="log the next frame of the running game (same as F10)")
    a3.add_argument("game_dir", type=Path, nargs="?")
    argv = sys.argv[1:]
    game_args = []
    if "--" in argv:  # everything after a bare -- goes to the game, untouched
        i = argv.index("--")
        argv, game_args = argv[:i], argv[i + 1:]
    a = ap.parse_args(argv)
    a.game_args = game_args
    if not DEV.is_dir() or not (DEV / "upstream").is_dir():
        subprocess.run(["hdiutil", "attach", "-nobrowse", str(ROOT / "dev.sparsebundle")], check=True)
    if a.cmd == "analyze":
        r = analyze(a.game_dir, a.exe, not a.no_hash)
        print((GAMES / r["slug"] / "REPORT.md").read_text())
        print(f"written: {GAMES / r['slug']}", file=sys.stderr)
        return 1 if any(f["severity"] == "blocker" for f in r["findings"]) else 0
    if a.cmd == "capture":
        return capture(a.game_dir)
    return run(a.game_dir, a)


def perf_summary(path):
    """Print measured frame-time stats from IZZ_PERF_LOG, split into 3D scenes (>=400 draws) and the rest."""
    if not path.exists():
        return
    rows = []
    for line in open(path):
        f = line.strip().split(",")
        if len(f) != 5 or not f[0].isdigit():
            continue
        try:
            rows.append((float(f[2]), float(f[3]) if f[3] else None, int(f[4])))
        except ValueError:
            pass
    rows = rows[60:]  # skip startup frames
    def stats(name, sel):
        if len(sel) < 30:
            return
        ft = sorted(r[0] for r in sel)
        gp = sorted(r[1] for r in sel if r[1] is not None)
        med = ft[len(ft) // 2]
        p95 = ft[int(len(ft) * 0.95)]
        gmed = f", GPU busy median {gp[len(gp) // 2]:.1f} ms" if gp else ""
        print(f"  {name}: {len(sel)} frames, median {med:.1f} ms ({1000 / med:.0f} fps), 95th pct {p95:.1f} ms"
              f" ({1000 / p95:.0f} fps){gmed}")
    print(f"performance (measured, {path}):")
    stats("3D scenes", [r for r in rows if r[2] >= 400])
    stats("menus/other", [r for r in rows if r[2] < 400])


def capture(game: Path | None) -> int:
    """Request a frame trace from the newest run (same as pressing F10 in the game)."""
    caps = [GAMES / slug_of(game) / "captures"] if game else list(GAMES.glob("*/captures"))
    runs = sorted((d for c in caps if c.is_dir() for d in c.iterdir() if d.is_dir()), key=lambda d: d.name)
    if not runs:
        print("no game run found", file=sys.stderr)
        return 1
    (runs[-1] / "trigger").touch()
    print(f"frame trace requested; it will appear in {runs[-1]}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
