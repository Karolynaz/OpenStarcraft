# Performance pass — 2026-12-06

Goal: keep large battles at 24 TPS on the original 3DS and smooth their frame
pacing, without changing gameplay results. Last physical-console evidence
(older builds): Terran battle ~10.7 FPS / ~19.8 TPS, Zerg ~12.5 FPS,
Protoss ~19.9 FPS. Nothing below has been measured on hardware yet.

## Where the simulation time goes (host profile)

`sample` on a host harness repeating the 720-frame arena stress battles
(Terran + Zerg, 30 runs each, renderer queries included):

| Area | Share of simulation samples |
|---|---:|
| `pathfinder_find_short_path` (short paths around units) | ~65% (Terran), ~45% (Zerg) |
| of which: unit-finder band scans in `pf_add_local_units` | ~11% |
| of which: `std::rotate` of 88-byte visited rows | ~10% |
| `get_default_priority_targets` → `find_units_noexpand` | ~5% |
| unit collision / finder reinsert | ~3–5% |

Loading is dominated by MPQ decompression and GRP decoding.

Checked and rejected: battle AI runs every 12th frame for all sides, but AI
frames cost 10.6 µs vs 10.3 µs for other frames (14400-frame AI battles), so
staggering it would not help and would change replays/saves. Software division
calls (`__aeabi_*div*`) are rare in hot simulation code; no change needed.

## Changes

Simulation (bit-exact; same results, faster):

- Pathfinder `insert_visited`/`insert_interval`: one `move_backward` shift
  instead of `std::rotate` swaps.
- Unit finder: entries carry the unit index; searches read a dense
  `unit_finder_boxes` mirror (20 bytes per unit, 34 KiB) instead of each
  ~1 KiB `unit_t`. `unit_t::unit_finder_bounding_box` stays authoritative;
  the mirror is updated at its four write sites, copied by `state_copier` and
  rebuilt after snapshot restore. Aimed at the 16 KiB L1 / no-L2 original
  3DS; on the host (large caches) it measures ~4% slower, so it needs an A/B
  check on hardware.
- GRP loading encodes each frame into one reused buffer and copies it once
  (no growth reallocations + `shrink_to_fit`). Host load ~174 → ~164 ms.

Main loop / rendering:

- Adaptive tick cap: 2 ticks per frame normally, up to 4 while the scheduler
  owes ≥2 ticks, so a slow renderer no longer drags the game below 24 TPS.
  Debt is still never discarded.
- Options → `Frame rate: Auto / 60 FPS / 30 FPS`. Auto switches to an even
  30 FPS after two seconds whose mean busy frame time exceeds 15.5 ms, and back
  to 60 after three seconds under 10.5 ms. `FramePacer` gained an interval.
- Sprite cache LRU eviction: one table scan collects the 128 oldest unpinned
  entries instead of a full 4096-slot scan per evicted frame.
- Counters for refused Citro2D draws (vertex buffer full) and cache evictions.

Diagnostics (CSV, only while logging is on): `native_us`, `scripts_us`,
`ai_us`, `battle_us`, `fog_memory_us` (mean per tick), `max_frame_ticks`,
`render_interval`, `busy_frame_us`, `draw_drops`, `cache_evictions`.
`tools/summarize_benchmark.py` reports them as `tick_phase_mean_us` and
`pacing`.

## Verification

- Determinism: per-tick rolling `state_digest()` over Terran/Zerg/Protoss
  stress battles (720 frames) and three AI battles (6000 frames) is identical
  before and after every simulation change (`f322e560 51b0f574 4f331bec
  0582dede ea160665 809938fb`), and identical to committed HEAD.
- Host stress tick time: Terran 332 → 305 µs after the pathfinder change
  (317 µs with the unit-finder mirror), Zerg 186 → 179 (185).
- Sprite cache ASan tests (all three races) pass; the composite pixel
  fingerprint matches HEAD (`0d5929767c2b9448`).
- ARM ELF builds and passes the ARMv6K / VFPv2 check.

## Not done, and why

- Whole-linear-heap flush in `C3D_FrameEnd(0)`: avoiding it needs Citro2D's
  private vertex buffer. Measure `frame_end_us` on hardware first.
- Larger heaps on New 3DS: requires replacing libctru's heap allocator; the
  36/8 MiB budget is kept as before.
- Terrain SD prefetch thread, audio callback wakeups, sprite sort by index:
  expected gains are small relative to their risk; revisit if the new CSV
  columns point there.
- Simulation on the New 3DS second core: largest possible gain, but a
  thread-safe view hand-off is a separate project.

## Hardware check

Run the three race battles with CSV on, Frame rate Auto, on an original 3DS
(and New 3DS with 804 MHz on/off). Compare `tps`, `fps`, `frames_over_50ms`
and the new phase columns with the previous logs. For the unit-finder mirror,
an A/B against a build without it isolates its effect on real caches.
