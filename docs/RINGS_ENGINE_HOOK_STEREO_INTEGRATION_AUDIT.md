# Rings engine-hook and stereo mixer integration audit

Date: 2026-12-18

## Scope

Source-only audit of the current CPU0 engine-render path. This is not a live
audio integration and does not change the firmware's audio behavior.

## Confirmed render path

The ALNK0 interrupt calls `audio_block()`, which calls `mix_block()`.
For each eligible track, `mix_block()` calls `mix_part()`; that calls
`track_render()` in `voice.c`.

Within `track_render()`:

1. The engine descriptor is selected once from `ENGINES[t->engine]`.
2. Per-track work runs once (`e->block(t)`, if present).
3. The generic voice loop computes envelope, pitch, modulation and calls
   `e->render(t, v, out, n, &m)` once for every active host voice.
4. After the voice loop, `e->post(t, out, n)` is called once, if present.
5. The return value of `e->post` is added to the rendered-voice count. A
   nonzero result therefore keeps the part on the active/tail path in
   `mix_part()`.

This makes `e->post` the only existing engine callback that is naturally
once-per-track/per-block rather than once-per-host-voice. It is a plausible
place to call a stateful Rings Part exactly once per 32-sample block, but it
is not sufficient as-is for production stereo integration.

## Why the existing callback cannot carry Rings stereo unchanged

The existing `engine_t.render` and `engine_t.post` callbacks receive one
`int32_t *out` mono part buffer. After `track_render()`, `mix_part()`
applies track DIST/INSERT and then maps that mono buffer to left/right using
the track pan law (or the mono SPREAD path).

The Rings C ABI instead exposes separate float `out` and `aux` channels.
The existing host test for independent OUT/AUX stereo mixing and the
validated float stereo hand-off establish that collapsing those channels
into the current mono engine buffer would discard the intended stereo image.
The established first-pass policy is OUT to left and AUX to right, applying
LEVEL/MUTE to both and PAN as stereo balance, while bypassing legacy mono
DIST/INSERT until a stereo-aware effects design is separately tested.
A Rings implementation placed only in `e->post` would therefore need either
to accept that loss (not recommended) or extend the mixer interface.

## Required integration shape

Before enabling engine ID 15:

- Keep the Rings Part state persistent per track and call its block process
  exactly once per track per `CTL` block, not once per active `voice_t`.
- Add a bounded, track-owned event hand-off from the completed producer
  transaction to that single block call. Do not copy the full transaction on
  the audio stack.
- Provide a stereo-aware engine/mixer hand-off for Rings OUT/AUX. The mixer
  should accumulate both channels into the same dry stereo buses as the
  existing part output, while preserving the already documented first-pass policy: independent OUT/AUX
  channels, shared LEVEL and MUTE, stereo-balance PAN, then the common master
  path. Bypass the legacy mono DIST/INSERT path for this first route; do not
  silently invent mono sends or cross-sum OUT/AUX. The exact insertion point
  needs regression tests and deterministic one-core/two-core behavior.
- Ensure the per-track post path reports active Rings tails so `mix_part()`
  does not stop rendering or drop the part's effects tail.
- Keep Rings on CPU0. The CPU2 split is based on a live-part mask and must
  continue to exclude the Rings track.
- Keep Clouds outside this Rings-only render hook unless the separate
  optional Clouds path is explicitly enabled and budgeted.

## Current blockers

1. Producer ownership adapters are not yet connected to the live
   sequencer/ARP/Marbles production call sites (see
   `RINGS_PRODUCER_ADAPTER_INTEGRATION_REVIEW.md`).
2. Existing engine callbacks are voice-oriented plus a mono post buffer;
   neither directly provides the once-per-track stereo Rings call.
3. The Rings transaction and DSP event bounds still require target stack and
   cycle measurement before widening.
4. The Rings C ABI currently uses float buffers; the stereo hand-off and
   target CPU cost must be measured in the real FM-1 link.

No firmware source or DSP overlay was changed by this audit.


## Refined mixer insertion point (source recheck)

A second pass against the current `voice.c` and `fx.c` narrows the
integration seam:

- `track_render()` cannot be the stereo producer: its public result is the
  mono scratch buffer `b`, and it owns the generic host-voice loop.
- `mix_part()` is the point where the part is converted into the stereo dry
  buses. It has access to the correct per-core accumulation buffers
  (`SM(l)` / `SM(r)`) and is also where the legacy mono DIST, INSERT,
  mute-ramp and LEVEL/PAN operations are applied.
- Therefore the Rings route should be a dedicated per-track branch in
  `mix_part()`, selected before calling `track_render()`. That branch must
  call the persistent Rings renderer exactly once for the block, skip the
  generic `voice_t` render loop and mono post-processing, and accumulate
  OUT/AUX through the stereo bus path. It must not call Rings from
  `engine_t.post`: that callback is still inside the mono `track_render()`
  contract.
- The renderer needs bounded track-owned scratch/output storage or a bounded
  stereo callback contract. It must not allocate two 32-sample arrays or copy
  an event transaction on the interrupt stack. For CPU2 builds, the same
  route must write only to that core's private `mixsum_t` buffers; the
  existing live CPU2 mask must continue to exclude the Rings track.
- The branch must preserve the common master pipeline after the per-track
  sums. Rings-specific LEVEL/MUTE/PAN handling must be explicit and tested;
  do not run mono DIST/INSERT on either channel or silently map through
  `mix_spread()`.

This is a source-grounded integration recommendation, not a patch. The exact
Rings state allocation, stereo scratch ownership, mute ramp, and tail return
contract still need to be implemented and tested. In particular, bypassing
`track_render()` means the Rings branch must not assume that generic
`engine_block()`, voice envelopes, or modulation bookkeeping has run for it.


## Per-track branch lifecycle obligations (follow-up audit)

The exact current `mix_part()` ordering adds several obligations to the
dedicated Rings branch:

1. Keep `mod_begin(t)` before reading the Rings parameter snapshot. It
   materialises the modulation matrix into `t->p` for this block. The branch
   must then take one coherent Rings patch/performance snapshot from those
   values; it must not bypass modulation simply because it bypasses
   `track_render()`.
2. Do not run the generic `T_SPREAD` / `mix_spread()` path on Rings. Rings
   already supplies two independent channels; generic spread assumes a mono
   voice sum plus a side buffer.
3. Implement a stereo equivalent of the performance mute ramp. The existing
   `perf_mute()` is mono and `perf_mute_sd()` expects the generic spread side
   signal. A Rings path must apply the same per-track ramp to both channels
   using the same `pf.mg[track]` state, exactly once per sample.
4. Finish with `mod_end(t)` on every exit path after `mod_begin(t)`. The
   current mono function has an early return that performs this cleanup; a
   new branch must not leak the temporary modulated values into stored track
   parameters.
5. `track_lfo_end()` is called for every live track after the core render
   joins, outside `mix_part()`. Keep it there; do not advance the Rings
   track's modulation/LFO block state a second time in the new branch.
6. The existing `t->tail` countdown only accounts for the mono DIST/INSERT
   effect tail after generic voices stop. It is not a Rings resonator-tail
   indicator. The current C ABI process functions return success/failure, not
   an activity/tail flag. A production route therefore needs an explicit
   bounded tail/activity contract (or a deliberate always-render policy);
   it cannot reuse `track_render()`'s voice count or assume `t->tail` keeps
   the Rings DSP alive.

These are integration requirements discovered by tracing the actual
`mix_part()`, `mix_block()`, and `perf_mute()` implementations. No firmware
source was changed.



## Rings tail/activity contract decision

The current C boundary makes the distinction explicit:

- `ric_rings_process_events()` returns 0 when the request was accepted and
  processed, and -1 when validation or processing failed.
- `ric_rings_process()` forwards that same status.
- Neither function reports signal activity, resonator energy, or whether a
  future block is still needed to preserve a tail. The return value must not
  be reinterpreted as a tail flag.

### Safe first integration policy: render while Rings remains selected

For the first production route, prefer a conservative always-render policy
while Track 1 is configured for Rings and its audio route is enabled:

1. Call the persistent Part once for every audio block, including blocks with
   no new note or strum events.
2. Treat the Rings branch as render-live for mixer scheduling while selected;
   do not use `track_render()`'s voice count or `t->tail` to decide whether
   to call it on the next block.
3. Apply performance mute to the output only. Muting must not stop DSP
   advancement, clear resonator state, or suppress tail rendering.
4. A hard route disable or engine replacement is a separate lifecycle event.
   It must have an explicit policy for draining, preserving, or resetting the
   persistent Part; it must not be conflated with a quiet output block.
5. Measure the continuous worst-case CPU cost for all five models and
   supported polyphony settings before enabling this policy in a release.

This is conservative about audio correctness: a resonator tail cannot be
truncated merely because its current output falls below an arbitrary
threshold. It is not yet a performance approval. Continuous processing may
consume more CPU than the generic voice path when no notes are sounding, so
the target-cycle budget is a release gate.

### Possible later optimization: DSP-owned tail state

If continuous processing proves too expensive, add a DSP-owned activity
contract only after defining and testing its semantics. It must distinguish
at least:

- request accepted/rejected (API status);
- new excitation or held-note activity;
- resonator tail still requiring advancement;
- safely quiescent state in which skipping a block cannot change future output
  beyond a documented error bound.

A simple instantaneous OUT/AUX amplitude threshold is not sufficient: a
quiet resonator can still contain energy that becomes audible after later
parameter changes, and a low-level tail may cross the threshold between
blocks. Any energy-based detector needs per-model/per-voice coverage,
hysteresis, a conservative decay hold, and tests for the quietest supported
damping, long tails, model changes, and resumed excitation. The DSP must own
that state because the mixer cannot infer internal resonator state from the
success/failure C return.

Do not add a guessed tail counter to the C ABI or mirror the generic
DIST/INSERT countdown. The next implementation decision is driven by target
CPU measurement: retain always-render if it fits; otherwise design and
validate a DSP-owned quiescence detector as a separate DSP change.


## Modulation ownership correction: per-track versus per-voice

A follow-up read of `mod.c` makes the Rings branch's modulation contract more
specific:

- `mod_begin(t)` returns 1 only when an applicable modulation slot exists.
  It sets `MOD(t).on`, computes per-block offsets, and temporarily writes
  those destinations into `t->p`.
- `mod_end(t)` restores the stored parameter values for the destinations
  saved by `mod_begin()`. Pair it on every branch exit when
  `MOD(t).on` is set; when no applicable slot exists, `mod_begin()` has
  made no temporary parameter changes and `mod_end()` is unnecessary.
- Per-track destinations include PAN, DIST, sends, RATE, VIB, and engine
  parameters E1..E8. Those are materialised in `t->p` and can be included in
  the Rings block snapshot, subject to the Rings parameter mapping.
- PITCH, CUT, SHP, and AMP are per-voice destinations. `mod_begin()` stores
  their terms in the modulation work record; the generic `track_render()`
  loop consumes them through `mod_voice()` for each `voice_t`.

Because the dedicated Rings branch intentionally bypasses
`track_render()`, it also bypasses `mod_voice()`. It must not claim that
all existing modulation destinations automatically work merely because it
calls `mod_begin()`. The first Rings integration must either explicitly
support and test a defined mapping for the per-voice destinations, or
document them as unsupported for Rings and prevent silent parameter
misinterpretation. The E1..E8 per-track path can remain supported through the
single coherent snapshot. This distinction must be reflected in the UI and
regression tests before engine ID 15 is exposed.

This corrects the earlier shorthand “finish with mod_end on every exit”:
the exact requirement is to restore modulation whenever `mod_begin()`
activated temporary per-block modulation state.


## LFO advancement when bypassing the generic voice renderer

A source trace through `voice.c` found a lifecycle dependency not covered by
the mixer insertion notes above:

- In the single-core build, `track_render()` calls `track_lfo_tick(t)`,
  which advances phase, handles wrap/S&H/SLEW, updates the waveform and
  advances fade once per block.
- In the CPU2 build, `track_render()` calls `track_lfo_adv(t)` on the
  part's rendering core. After the CPU join, `mix_block()` calls
  `track_lfo_end(t)` once for each live track. This split preserves shared
  random-number draw ordering and avoids doing the end phase before all part
  renders have completed.
- A Rings branch that skips `track_render()` skips the LFO phase advance.
  The existing post-join `track_lfo_end()` does not advance phase by itself:
  it only consumes wrap state and updates the derived LFO values.

Therefore “leave `track_lfo_end()` in its existing once-per-block location”
is necessary but not sufficient. The Rings integration must arrange exactly
one LFO phase advance per audio block as well. On one core this means the
same tick semantics as `track_lfo_tick()`. On CPU2 it means an advance on
the correct part-render core, followed by the existing post-join end step.
Do not call both the combined tick and the post-join end, or advance twice.

This is particularly important because the modulation matrix's per-block
LFO source, DEPTH, S&H and SLEW values depend on this lifecycle. The exact
helper visibility/call seam must be designed before adding the Rings branch;
do not duplicate the LFO algorithm in `fx.c`.


## Generic voice lifecycle that a Rings-owned Part must not inherit by accident

A further trace through `voice.c` separates the remaining `track_render()`
work into generic-host-voice behavior and per-track behavior:

- `esync_coef(t)` computes the block's ATK/DEC/REL coefficients from
  `P_ESYNC`, tempo, and the track's ATK/DEC/REL parameters. Its only consumer
  in this path is `env_tick(t, v)`, which advances each generic `voice_t`
  envelope. Rings has its own DSP envelope/excitation lifecycle; bypassing
  `track_render()` also bypasses this host ADSR. Do not run `esync_coef()`
  merely to make the Rings path look like the generic path. If Rings is meant
  to respond to the host ATK/DEC/REL controls, define an explicit mapping into
  Rings parameters and test it; otherwise expose/document those controls as
  unsupported for Rings.
- The generic voice loop owns pitch glide (`pitch_cur` / `gstep`),
  velocity scaling, host envelope amplitude, host LFO-to-AMP/PITCH/FLT/SHP
  modulation, engine-specific `amp` / `ownenv` / `done` callbacks, and
  per-voice `mod_voice()`. None of these are automatically applied to the
  persistent Rings Part. Rings must use its own event/parameter semantics or
  receive an explicit, tested translation; do not emulate them by allocating
  dummy `voice_t` instances.
- `track_render()` also smooths the per-track MIDI pitch-bend state
  (`midi_bend_q8[]` toward `midi_bend_target[]`), then combines it with
  global tune and LFO/envelope pitch terms for each host voice. A dedicated
  Rings branch skips that smoothing and pitch calculation. Decide explicitly
  whether global tune and MIDI bend are applied to Rings pitch, and if so
  provide a once-per-block/once-per-track mapping that preserves the existing
  smoothing cadence. Do not assume the Rings note-event adapter already
  includes these host pitch terms.
- `e->block(t)` is called once per track by `track_render()` when the
  selected generic engine descriptor supplies it (the source comment cites
  WHEEL/rotor work). Rings' persistent Part processing is itself its per-block
  DSP work; do not call a generic engine block callback for a Rings Part.
- `engine_block(t)` contains generic host-engine switch/fade handling,
  waiting-note replay, engine-memory claiming, and old engine parameter
  snapshots. In the current `voice.c` revision it has a definition but no
  call site in that translation unit, so this audit does not assume that it
  currently runs on every block. Regardless, the Rings route must define its
  own safe Part reset/drain/preserve behavior when the selected engine changes;
  generic voice fade fields and `t->tail` do not manage Rings resonator state.

The distinction is important: preserving `mod_begin/end` and the LFO tick is
not equivalent to preserving the generic voice lifecycle. The Rings branch
should implement only the host controls deliberately mapped to Rings, while
leaving generic voice envelopes, voice allocation/stealing, engine callbacks,
and mono voice fades out of the Rings DSP path.


## Pitch-bend ownership and reset semantics

The MIDI control source confirms that pitch bend is not part of the Rings
note-event payload by implication:

- `midi_expression()` writes the channel's RPN-configured bend range into
  `midi_bend_target[track]`. Channels routed to the same track share one
  live bend value; the last controller update wins.
- `track_render()` advances `midi_bend_q8[track]` toward that target once
  per rendered block, using a quarter-distance smoother with a minimum step
  of one Q8 unit. It then converts the smoothed value into semitone and
  residual fine-pitch terms.
- Drum engine selection clears both current and target bend. MIDI track
  ownership reset and MIDI route reassignment also clear the bend state.
  These are live performance/controller semantics, not preset patch values.

Consequently, if Rings is to honor MIDI pitch bend, the dedicated branch must
consume the same per-track target/current state and preserve the once-per-block
smoothing and reset behavior. The implementation should factor a shared
per-track bend-advance helper or otherwise provide a single owner; it must not
advance the smoother in both `track_render()` and the Rings branch during
transitions. The final bend-to-Rings-pitch conversion needs a documented unit
and range (the host currently stores Q8 semitones) and tests for center,
positive/negative extremes, RPN range changes, route reassignment, and
track panic/reset. The MIDI controller source is producer-owned in this
workstream; this is an integration contract only, not a request to edit it.


## Performance mute: the existing stereo helper is not yet behavior-compatible

The source review found a concrete gap between the tested Rings stereo hand-off
helpers and the host's live performance mute semantics:

- `perform.c:perf_mute()` advances `pf.mg[track]` toward zero or unity by
  `PERF_SLOPE` for every sample, then applies that gain to the mono part
  buffer. This gives a short ramp on mute and unmute.
- `perf_mute_sd()` applies the same per-sample gain to both the mono sum and
  SPREAD side buffer, advancing `pf.mg[track]` only once.
- The current `rings_stereo_mix.h` / `rings_stereo_render.h` helpers accept
  a boolean `muted` and hard-zero both channels. They do not consume or
  advance `pf.mg[]`; using them directly in `mix_part()` would bypass the
  existing ramp and can click on performance-key transitions.

The production stereo path therefore needs a stereo-aware performance-mute
helper that uses one track gain state and advances it once per sample, applying
the identical gain to OUT and AUX. It must be called once for the track block,
not once per channel, and must run while the mute is ramping back to unity as
well as while the key is held. The current boolean helper remains useful for
isolated mix tests but is not a drop-in replacement for `perf_mute()`.

The expected ordering remains: convert OUT/AUX to the FM-1 part-buffer scale;
apply the shared performance-mute ramp to both channels; apply LEVEL and the
existing balance PAN law independently; accumulate into the core-private
stereo sums. Keep the common master performance layer after the CPU join.
Legacy mono DIST/INSERT remain bypassed unless a separately validated
stereo-aware effect implementation is introduced.


## CPU2 split cost accounting for a CPU0-only Rings renderer

A final mixer-scheduling trace found that keeping Rings off CPU2 is necessary
but not sufficient to keep the dual-core load estimate correct:

- In CPU2 builds, `mix_part()` obtains `nr` from `track_render()` and writes
  `part_cost[]` as the generic rendered-voice count multiplied by
  `ENG_VCOST[]`, plus the generic DIST/INSERT allowance.
- `mix_split()` sums `part_cost[]` for all live parts when estimating the
  total CPU0 workload. Its candidate masks are filtered through
  `live_cpu2_part_mask()`, so Rings remains fixed on CPU0, but its measured
  or estimated work still contributes to the CPU0 side of each candidate
  split.
- A dedicated Rings branch that skips `track_render()` cannot use its return
  count as a Rings cost. Leaving the Rings slot stale or zero would make the
  splitter underestimate fixed CPU0 work and could assign too much of the
  remaining work to CPU2.

The production Rings branch must therefore update its live-slot
`part_cost[]` with a conservative Rings-specific cost estimate, including
the continuous-render policy and any stereo conversion/mix overhead. The
estimate must be based on target measurements across all five models and
supported polyphony settings; it must not be represented as a generic voice
count. Keep the Rings bit excluded from every CPU2 dispatch mask regardless
of the cost value. Until target measurements exist, do not claim the current
dual-core balancing estimate remains valid after connecting the branch.

This is an additional integration requirement only. No firmware source or
diagnostic baseline was changed.

## Performance-mute state ownership and stereo helper boundary

The mute-ramp implementation is private to `perform.c`:

- The gain array `pf.mg[NTRK]`, the current performance activity mask
  `pf.act`, and the per-block `pf.mute` mask are members of a file-local
  state object.
- Both `perf_mute()` and `perf_mute_sd()` are file-local functions. The
  mixer in `fx.c` does not own or directly access the ramp gain.
- `perf_begin(n)` updates `pf.act` and `pf.mute` before track rendering.
  The mute bit remains set while the key is held or while that track's gain
  is still returning to unity. The existing mono mixer calls its helper only
  when the corresponding bit is set.

Consequently, adding a stereo helper beside the Rings mixer in `fx.c` and
trying to reproduce the ramp from a copied gain variable would create a
second, unsynchronised mute state. The correct seam is a new file-local or
declared `perform.c` stereo operation that accepts both channel buffers and
advances the one existing `pf.mg[track]` state once per sample, applying
the same gain to both. Keep `pf.act` and `pf.mute` authoritative in
`perform.c`; expose only the narrow operation needed by `fx.c`, and call
it once for the Rings track when its mute/ramp bit is set. Add tests for
mute, unmute, repeated blocks, and equality of the left/right gain sequence.

This avoids exposing the private performance state or duplicating its
transition logic. It is an implementation boundary clarification; no
firmware source was changed.

## Streaming bridge persistent-memory cost

A source-level size audit of `rings_stream_bridge.h` found that the bridge's
embedded converter histories and audio buffers are substantial persistent
state, not negligible temporary scratch:

- The two rate-converter histories contain
  `2 converters × 2 channels × 96 floats × 4 bytes = 1,536 bytes`.
- The three Rings-rate arrays (`exciter`, `rings_out`, `rings_aux`) contain
  `3 × 141 floats × 4 bytes = 1,692 bytes`.
- The two FM-rate return arrays (`fm_out`, `fm_aux`) contain
  `2 × 130 floats × 4 bytes = 1,040 bytes`.
- Converter phase/cursor/count/direction fields add a further 40 bytes on the
  current field layout.

That is **4,308 bytes per bridge instance** before the event queue, block
scheduler, stream counters, alignment, or enclosing track state. The event
queue itself reserves 16 entries; its exact padded size is ABI-dependent.
A direct per-track instance therefore needs an explicit RAM/POOL allocation
and budget review before production connection. Do not assume these arrays can
be placed on the interrupt stack, and do not multiply the bridge by additional
tracks: the current product scope has only one Rings track.

The bridge also uses small bounded locals while processing (including a
copied event scheduler and converter output pairs); those must be included in
the target call-chain stack audit separately from its persistent object size.
The host tests establish stream continuity and exact 32-frame return counts,
but they do not establish that this persistent footprint fits the FM-1
production memory budget or that the complete bridge call chain fits the
supervisor stack.

This is a memory-accounting finding only. No firmware source, allocation,
diagnostic baseline, or build configuration was changed.

### Refined stream-object and call-local accounting

The bridge declaration confirms that the earlier 4,308-byte figure was only
the converter state plus five audio arrays, not the complete stream object.
The additional scheduler storage is ABI-alignment dependent:

- Event scheduler: 16 entries, each containing a 64-bit frame and one source
  byte, plus a 64-bit cursor and count. The event entry may occupy 12 or 16
  bytes depending on the target ABI's `uint64_t` alignment.
- Block scheduler: pointer, two 32-bit counters, and five byte flags, with
  padding determined by target alignment.

The resulting stream object is expected to be approximately **4,532–4,604
bytes** from the declared fields. This is a source-layout estimate, not a
substitute for target-compiler `sizeof(ric_rings_stream_t)`. The bridge
currently has one stream object design, matching the single Rings track.

The process function also declares a full local copy of the event scheduler
(approximately 204–272 bytes depending on ABI alignment), two pairs of
two-float converter outputs (16 bytes total), a copied performance state,
and a one-event ABI record. These source-level locals are roughly 256–324
bytes before callee frames, saved registers, alignment and compiler inlining
decisions. They are not part of the persistent object-size figure and must
be measured from target disassembly/stack watermark rather than inferred as
a complete stack total.

The required next check is to expose or record target
`sizeof(ric_rings_stream_t)` and verify placement in the FM-1 RAM/POOL map;
the stack watermark diagnostic remains necessary for the integrated call
chain. No production allocation or mixer connection is implied.
