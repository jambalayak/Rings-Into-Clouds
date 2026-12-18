# Rings Per-Block Track Lifecycle Adapter

Status: design contract; not production-connected.

This note defines the work a native Rings branch in `fx.c:mix_part()` must own when it bypasses the generic `track_render()` path. It does not authorize connecting the renderer or changing producer-owned MIDI/sequencer code.

## Required block sequence

For the live Rings track (currently Track 1), each audio block must preserve the generic path's shared track lifecycle:

1. Begin the track modulation snapshot with `mod_begin(t)`. Rings reads the temporarily modulated per-track parameters from `t->p`. Always pair a successful begin with exactly one `mod_end(t)`, including error, mute, and early-exit paths.
2. Advance the per-track MIDI bend smoother exactly once. The target is written by `midi_control.c:midi_expression()`; the current/target arrays live in `voice.c`. The smoother currently runs only inside `track_render()`, so bypassing that function freezes Rings bend. Factor the existing arithmetic into one shared per-track helper used by both generic rendering and Rings. Do not edit the MIDI producer or duplicate the smoothing formula in `fx.c`.
3. Advance the LFO exactly once, using the existing implementation and core split:
   - Single-core: `track_lfo_tick(t)` (advance plus end-of-block waveform/fade work).
   - CPU2 build: Rings remains CPU0-only; call `track_lfo_adv(t)` during Rings rendering and leave `track_lfo_end(t)` to the existing post-join loop in `mix_block()`. Do not call `track_lfo_tick()` as well.
   - Keep the current order: `mod_begin()` samples the prior block's LFO value; the tick/advance follows, as in `track_render()`.
4. Snapshot the resulting block controls needed by Rings (patch, performance, modulation destinations, bend, global tune, and any supported LFO-derived destinations). Do not retain pointers into temporarily modified `t->p` beyond the block.
5. Advance the persistent Rings DSP once for the complete block/event schedule, even when there are no new events or the output is muted. Output muting must not freeze resonator state.
6. Convert independent OUT/AUX channels into FM-1 mix representation, apply the stereo performance-mute ramp once to both channels, then apply track LEVEL/PAN and add to the stereo accumulators. Do not also run the mono or SPREAD mute path; that would advance the same ramp twice.
7. Close modulation with `mod_end(t)` on every path.

## Explicit compatibility boundaries

- `mod_begin()` applies track-level matrix destinations to `t->p` and computes matrix state including DEPTH. It does not apply per-voice modulation.
- `mod_voice()` applies per-voice PITCH/CUT/SHP/AMP using voice-specific ENV/VEL/KEY/RND sources. Rings has no generic `voice_t` lifecycle. Each destination/source pair must be explicitly mapped to Rings or explicitly declared unsupported; do not silently treat per-voice sources as track-level values.
- Generic `esync_coef()`, `env_tick()`, pitch glide, velocity amplitude, engine callbacks, and generic voice fade are not automatically inherited by the persistent Rings Part. Rings' own excitation, note ownership, release, and resonator tails remain authoritative unless a deliberate mapping is implemented.
- Generic `track_render()` also smooths MIDI bend once per block. The Rings branch must share that state transition, including drum/retired/reset semantics where applicable. MIDI route reassignment and owner reset clear both current and target values in producer-owned code; keep those writers unchanged.
- Engine replacement, route disable, panic, and track reset need explicit Rings drain/preserve/reset behavior. Do not use generic `t->tail` or generic voice activity as a proxy for resonator quiescence.

## CPU2 split accounting and ownership

- Rings must remain excluded from every CPU2 dispatch mask.
- The Rings branch must nevertheless write a conservative live-slot `part_cost[]` estimate for CPU0 work. The generic estimate (`nr * ENG_VCOST[]` plus insert allowance) is not valid for a dedicated Rings Part.
- The estimate must cover the selected model/polyphony, continuous block advancement, event scheduling, rate conversion, float-to-FM conversion, stereo mute, LEVEL/PAN, and mix insertion. Until measured target costs exist, do not claim dual-core balancing is safe after integration.
- Do not modify the shared split algorithm merely to hide missing Rings cost accounting.

## Required host tests before mixer connection

1. Modulation begin/end restores every temporarily changed parameter on success and all failure/early-return paths.
2. Track-level modulation snapshot uses the same prior-block LFO value/order as generic rendering.
3. Bend helper preserves the exact existing quarter-distance/minimum-step arithmetic, reaches target without a permanent residual, and advances exactly once per block in either generic or Rings rendering.
4. Bend center, positive/negative extremes, RPN range changes, route reassignment, drum selection, panic/reset, and engine transition behavior.
5. LFO single-core and CPU2 paths advance phase exactly once; wrap, S&H random draw ordering, polarity, and fade match the existing generic path.
6. Unsupported per-voice modulation destinations are rejected or explicitly ignored by a documented policy; supported mappings have source-specific tests.
7. Muted/no-event Rings blocks continue DSP advancement and preserve resonator tails.
8. CPU2 masks never contain Rings; cost accounting never leaves a stale or zero cost for an active Rings slot.
9. Stereo mute ramp advances once per sample and applies identical gain to OUT/AUX; no mono/SPREAD mute path is also called.

## Non-goals

This design note does not connect the production mixer, change producer-owned files, alter track count, enable CPU2 Rings rendering, change diagnostic baselines, or authorize firmware installation/flashing. Target CPU and hardware stack measurements remain separate release gates.
