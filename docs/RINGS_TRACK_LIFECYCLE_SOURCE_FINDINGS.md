# Rings Track Lifecycle: Source-Level Findings

This supplements `RINGS_TRACK_LIFECYCLE_ADAPTER.md` with details verified against the current `feature/rings-audio-consumer` source.

## Modulation snapshot semantics

- `mod_begin(t)` sets `MOD(t).on = 0` before checking whether any eligible track-level slot or aftertouch destination exists. It returns 0 when no snapshot is active, otherwise sets `MOD(t).on = 1`, computes DEPTH first, accumulates per-track offsets, and temporarily writes the destinations into `t->p`.
- The caller in `mix_part()` currently ignores the return value and later tests `MOD(t).on` before calling `mod_end(t)`. The Rings branch should retain this convention: call begin once; close only when `MOD(t).on` is set; do so on every exit path.
- `mod_begin()` computes its LFO input from `t->lfo_val` and `t->lfo_fade` before the current block's LFO advance. This is explicitly the previous block's LFO value.
- Per-voice modulation remains separate. `mod_voice()` consumes voice ENV/VEL/KEY/RND sources and writes PITCH/CUT/SHP/AMP adjustments into a generic voice modulation structure. A persistent Rings Part has no such structure by default.

## LFO ordering verified in source

The generic path order is:

1. `mix_part()` calls `mod_begin(t)`.
2. `track_render()` computes block LFO-dependent generic values from the previous block's `lfo_val`, after applying matrix DEPTH.
3. The LFO advances using the temporarily modulated track parameters.
4. In a one-core build, `track_lfo_tick()` advances phase and immediately performs wrap/S&H, waveform, polarity, and fade work before returning to the rest of voice rendering. `mod_end()` happens later in `mix_part()`.
5. In a CPU2 build, `track_lfo_adv()` advances phase on the part-rendering core and records wrap state. After all parts finish and the cores join, `mix_block()` calls `track_lfo_end()` once per live track, in track order. This defers shared RNG draws and waveform/fade updates until after rendering, preserving the single-core draw order.
6. `mix_part()` calls `mod_end()` before returning, so the dual-core post-join `track_lfo_end()` sees restored stored parameters, not the temporary modulation snapshot. This is the existing generic CPU2 behavior and must be matched rather than “simplified”.

For Rings:
- One-core: call the existing `track_lfo_tick(t)` exactly once while the modulation snapshot is still active.
- CPU2: call `track_lfo_adv(t)` exactly once during CPU0 Rings rendering while the snapshot is active; do not call `track_lfo_end()` there. The existing post-join `mix_block()` loop performs the end phase for all live tracks, including Rings, after `mod_end()`.
- Do not advance phase again in the post-join loop. Do not call combined tick in a CPU2 build.
- Preserve the hostsim skip/frozen semantics in tests if reusing the existing helpers.

## CPU2 split observations

- The split cost array is indexed by live-slot index in the runtime build, not by the project track index. Existing generic code writes `part_cost[project_live_part(project_track_index)]`.
- `mix_split()` only considers candidate masks that are unchanged by `live_cpu2_part_mask(mask)`; this filters ineligible parts before balancing.
- `c1_parts()` applies the same mask filter defensively before dispatching work to CPU2.
- The Rings-specific live slot must therefore have a conservative CPU0 cost estimate updated every rendered block, while the mask filter must continue to exclude it from CPU2.
- The exact implementation of `live_cpu2_part_mask()` is outside `fx.c`; confirm its current definition and test it directly before any production wiring. The current `fx.c` comments and call sites establish that it is the ownership gate, but do not replace a test of its implementation.

## Important caveat

This source audit does not yet prove that the generic LFO helpers are callable from a proposed Rings location in all build variants, nor that a Rings-specific bend helper can be factored without producer-owned edits. Those are implementation and host-test gates. No production mixer code is changed by this note.
