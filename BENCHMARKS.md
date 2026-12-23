# Benchmarks

Every number here was measured on one machine: Mac Studio, Apple M4 Max (14 CPU / 32 GPU cores), 36 GB, macOS 27.2.1.
Nothing is estimated.

## Build and tool timings (measured, M4 Max, release builds inside the APFS image)

| Item | Time | Date |
|---|---|---|
| ASPF `pe-image` + `dxil-metal` + `d3d12-metal` (cold, on exFAT) | 1m 16s | 2026-12-19 |
| ASPF `port-runner` (cold) | 6m 22s | 2026-12-19 |
| DXC from source (`ninja dxc`, 1332 steps) | 1m 44s | 2026-12-19 |

## Test wall times (includes process start, PE load, shader compile)

| Test | Seconds | Run |
|---|---|---|
| 01_clear | 1.06–4.39 (first run after rebuild is slowest) | 2026-12-19 |
| 02_triangle | 1.15–1.73 | 2026-12-19 |

These are correctness-test times, not performance numbers.

## NARUTO X BORUTO Ultimate Ninja STORM CONNECTIONS (2026-12-19, M4 Max)

Measured from `d3d11 frame stats` timestamps in run 20261219-203655 (native shader compiler, interpreter/JIT,
no AOT, 2560x1440 borderless fullscreen, game cap 60 fps):

| Scene type | Frames | Median frame time | p95 | Average fps |
|---|---|---|---|---|
| 3D (300–1,220 draws) | 3,074 | 44 ms | 69 ms | 15.3 |
| Static language screen | — | — | — | ~55–60 (capped) |

## NARUTO X BORUTO Ultimate Ninja STORM CONNECTIONS (2026-12-20, M4 Max)

All rows are measured by `IZZ_PERF_LOG` (per-present CPU timestamps plus GPU busy time from Metal command
buffer timings) and summarized by `izz run`, skipping the first 60 frames. Settings: 2560x1440, high
(motion blur, glare, MSAA on, shadows 2), game cap 60 fps, full GPU barriers (`AW2_LEGACY_BARRIERS=1`),
code fully AOT-recompiled. "3D" = frames with ≥ 400 draws (fights, 3D menus).

| Run | Build | 3D median | 3D p95 | 3D GPU busy | Menus median |
|---|---|---|---|---|---|
| 20261220-022120 | barriers fix (7c54749) | 42.9 ms (23 fps) | 63.3 ms (16 fps) | 29.3 ms | 23.1 ms (43 fps) |
| 20261220-023323 | same + pass timing on (profiling overhead) | 46.1 ms (22 fps) | 68.1 ms | 31.2 ms | 20.8 ms (48 fps) |
| 20261220-025308 | encoder-leak fix + buffer renaming (80c44b1) | 31.8 ms (31 fps) | 50.5 ms (20 fps) | 22.3 ms | 17.0 ms (59 fps) |
| 20261220-033146 | + recording/thread-stack leak fix, non-blocking GetData (5f23af5) | 31.9 ms (31 fps) | 41.5 ms (24 fps) | 22.3 ms | 17.0 ms (59 fps) |
| 20261221-013442 | + `IZZ_EVENT_FRAME_LAG=1`, after Xcode 27.3 update (new Metal compiler) | 35.7 ms (28 fps) | 52.0 ms (19 fps) | 25.5 ms | 17.8 ms (56 fps) |
| 20261221-015331 | + early submit at render target changes (patch 0019), lag off | 25.3 ms (39 fps) | 36.8 ms (27 fps) | 23.0 ms | 16.7 ms (60 fps) |
| 20261221-020120 | fine-grained barriers (`AW2_LEGACY_BARRIERS=0`), before patch 0020: black flash in ultimate jutsu | 16.7 ms (60 fps, capped) | 19.9 ms (50 fps) | 12.4 ms | 16.7 ms (60 fps) |
| 20261221-025255 | fine-grained barriers + patch 0020 (now the default) — no visual problems (user-confirmed) | 16.7 ms (60 fps, capped) | 17.7 ms (56 fps) | 10.9 ms | 16.7 ms (60 fps) |
| 20261221-025750 | **5120x2880**, high, MSAA on (5K display) | 33.3 ms (30 fps) | 42.4 ms (24 fps) | 32.1 ms | 25.8 ms (39 fps) |
| 20261221-030238 | 5120x2880, high, MSAA off | 34.0 ms (29 fps) | 43.7 ms (23 fps) | 32.9 ms | 20.4 ms (49 fps) |
| 20261221-034001 | 5120x2880, MSAA off, **game update (exe 2026-07-10)**, PORT_PASS_TIMING=1 | 31.8 ms (31 fps) | 46.0 ms (22 fps) | 31.4 ms | 24.1 ms (42 fps) |

Run 20261220-031150 ran under `MallocStackLogging` (28 fps) and is not a benchmark.

Host memory (RSS sampled every 20 s): before 80c44b1 it grew ~35 MB/s (user saw 46 GB in the Metal HUD);
with 80c44b1, ~7 MB/s (10 GB after 14 min). With 5f23af5 (patch 0017), RSS stayed at 4.7–4.8 GB from minute 2 to minute 8 of run 20261220-033146
(flat).

### 5K GPU breakdown (run 20261221-034001, pass timing, heavy fight frame ~35 ms GPU)
- 98% of GPU time is in ~120-130 render passes; compute and clears are under 1 ms. GPU idle between passes is about 0.5 ms.
- No single pass dominates: the largest is ~1.4 ms. Cost is spread over the full-resolution passes, so it scales with pixel count.
- Top shaders: one full-screen pixel shader (9225d7f38c8eb938, one draw, ~3 ms/frame at 5K), the shadow-map passes
  (2048x5120, ~2.5-2.8 ms, independent of resolution), and a G-buffer pass group (~5 ms, 31 draws).
- MSAA on vs off made no measurable difference in fights (32.1 vs 32.9 ms GPU).
