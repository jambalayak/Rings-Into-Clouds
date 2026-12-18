# Rings Delay-Line Telemetry Seam Audit

Status: source-level design audit only. No code changes.

Pinned sources:
- Rings: `pichenettes/eurorack` `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- stmlib submodule: `pichenettes/stmlib` `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`

## Confirmed delay-line implementation

The pinned `stmlib::DelayLine<T, max_delay>` has a private `line_[max_delay]`, `write_ptr_` and `delay_`. `Write(sample)` overwrites exactly `line_[write_ptr_]`, then moves the pointer backwards with wraparound. `Reset()` fills the complete line with zero and resets pointer/delay.

This is a clean rolling-energy seam: immediately before overwrite, read the old sample at the write pointer; update a sum of squares by subtracting old² and adding new²; then perform the existing write and pointer update. No scan and no extra per-sample memory traffic across the whole buffer are needed.

However, the generic template is used broadly. Adding an unconditional accumulator member would add RAM to every DelayLine instantiation in every engine. The safer experiment is an opt-in tracked specialization/template policy, enabled only for Rings tail-bearing buffers. Keep the default template behavior, layout and generated code unchanged for all existing users.

## Exact Rings delay-line inventory

From `rings/dsp/string.h`, `Part` owns:
- 8 String objects (`kNumStrings = kMaxPolyphony * 2`)
- each String has one 2048-float main delay line and one 1024-float stiffness delay line
- 4 Plucker objects, each with one 256-float comb delay line

That is 16 String delay lines plus 4 Plucker comb delay lines: **20 candidate tracked buffers per Part**.

If each tracked buffer stores one 32-bit rolling sum-of-squares, the incremental accumulator storage is **80 bytes per Part**, excluding alignment and any optional diagnostic counters. This is an exact structural count from the declarations, not a target linker measurement. It does not include the existing delay sample arrays, which are already part of the Part footprint.

The String buffers are initialized/reset in `String::Init()`; Plucker comb buffers are initialized/reset in `Plucker::Init()`. A tracked accumulator must be reset to zero in the same operation that clears its sample array. The current delay-line `Reset()` already performs an O(N) clear, so setting the sum to zero adds negligible work to reset.

## Per-write work

For each tracked write, the accounting adds:
1. load the sample that is about to be overwritten;
2. calculate old² and new²;
3. subtract old² and add new² to the rolling sum;
4. write the new sample and advance the existing pointer.

This is constant work per write, independent of delay capacity. It avoids an O(N) scan per audio block.

The actual number of writes is not uniform:
- Plucker comb: one write per rendered sample in its active Process span.
- String main line: one write per effective internal sample; low-frequency source-ratio handling can change writes per outer sample.
- String stiffness line: writes only when the dispersion/allpass path calls `Allpass()`; this depends on dispersion and delay geometry.

Therefore a blanket “20 buffers × block size” estimate is not an accurate CPU cost. The target benchmark must count the actual tracked Write/Allpass operations for worst-case model, pitch, dispersion, polyphony and event patterns. The additional arithmetic is likely small compared with the existing delay reads/interpolation and filters, but no cycle claim is made until target measurement.

## Why a generic tracked template needs care

The current `DelayLine` template has only `T` and `max_delay` parameters. An unconditional member changes the size of every instantiation. A new opt-in boolean/policy parameter or Rings-local tracked wrapper can isolate the extra state.

A wrapper must preserve all existing semantics exactly:
- pointer moves backwards;
- integer, fractional and Hermite read indexing remains unchanged;
- Allpass reads the same sample and writes the same value;
- WriteRead order remains write then read;
- Reset zeroes the array and energy accumulator;
- default/untracked instances compile to the existing implementation without accumulator storage or arithmetic.

The String class currently exposes `mutable_string()` for the main delay only. It does not expose the stiffness line or internal filters. The Plucker delay line is private. This supports instrumenting the delay-line type itself rather than trying to inspect buffers from Part.

## What rolling energy proves — and what it does not

For finite samples, sum-of-squares over the complete circular buffer is a stronger state measure than current read tap or output peak: every stored sample contributes, including values not currently selected by fractional/Hermite interpolation.

It is not by itself a proof of future inaudibility. A read interpolation can combine several neighboring samples; allpass/feedback paths can transform or recirculate energy; damping/filter coefficients and parameter changes affect the relationship between stored energy and later output. A rigorous bound needs conservative gains for the actual read/interpolation/filter/feedback path and validation over the supported parameter domain.

Numerical requirements:
- reject or explicitly handle non-finite writes; do not let NaN poison the accumulator;
- periodically compare the rolling value with a full-buffer test oracle to quantify floating-point drift;
- clamp only tiny negative roundoff, never hide a material mismatch;
- test wraparound, repeated overwrite, reset, long-duration feedback and parameter changes;
- use a conservative threshold with margin; equality to a threshold is not enough if future processing can amplify it.

For test builds, expose a full scan or test-only accessor. Do not run full scans on every target block.

## Filter-state seam findings

The pinned stmlib `Svf` stores two private integrator states and exposes coefficient getters but no state-energy accessor. `OnePole` stores one private state. `DCBlocker` stores previous input/output. `NaiveSvf` stores low-pass/band-pass states. These state classes can support low-overhead telemetry through narrowly scoped read-only state accessors or optional tracked variants, but those accessors must not change DSP arithmetic.

Rings-specific state needing coverage:
- Modal: every active Resonator mode SVF state and each voice excitation filter.
- String: FIR history, IIR damping SVF, DC blocker, dispersion-noise and bridge/interpolation state, in addition to the two tracked delay lines.
- Plucker: comb delay energy and Plucker SVF state.
- FM: amplitude/brightness envelopes, gain, FM smoothing, previous-sample feedback and Follower's two NaiveSvf states, detector envelopes and centroid.
- Part: any shared state that can emit or change later output. The limiter peak follower is a gain-control state, not a tail generator by itself; determine whether it needs to be drained/reset for a seamless route handoff separately.

The best initial filter experiment is read-only state accessors in test-only builds to establish the required reference metrics. Only after those tests show a useful and conservative state measure should a production telemetry path be added. Avoid adding a second per-sample energy accumulator to every filter before knowing whether simple state magnitude checks at block boundaries suffice.

## Design refinement

The best low-risk sequence is:

1. Add test-only delay-buffer scans and test-only filter-state inspection in the pinned host checkout.
2. Build worst-case and adversarial fixtures that demonstrate when output meters under-report internal state.
3. Prototype opt-in rolling energy on only the 20 Rings tail-bearing delay buffers; compare every operation against full scans.
4. Measure target cost for the actual model/write distributions and persistent RAM delta.
5. Derive/validate a conservative state-to-output bound for each model before exposing `IsQuiescent()`.
6. Keep drain disabled (never report quiescent) for any model/state category without a validated bound.

This does not authorize production integration. It is a measured prototype proposal only.

## Explicit non-goals

No production code, upstream DSP modifications, host audio routing, producer-owned sequencer/MIDI edits, baseline changes, CI thresholds, track-count changes, CPU2 Rings dispatch, hardware flashing or installation.
