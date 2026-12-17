# Rings DSP Persistent Block-Time Interpolation Design

Date: 2026-12-18
Pinned Rings upstream: pichenettes/eurorack
Commit: 08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4
Pinned FM-1 stmlib: pichenettes/stmlib
Commit: d18def816c51d1da0c108236928b2bbd25c17481

## Purpose

Specify how the event-bounded voice renderer can split a single FM-1 audio
block without restarting block-time interpolation or changing the legacy
once-per-block control cadence. This is a design note; no production DSP is
changed here.

## Core rule

A render span is only a scheduling boundary. It must not become a new DSP
control block.

For every parameter whose legacy trajectory is defined over the original
Part block, initialize its trajectory once using the original block length.
Every segment then consumes that same trajectory state. Never construct a
fresh `ParameterInterpolator(state, target, segment_size)` at each event
boundary.

The pinned `ParameterInterpolator` implementation has:
- initial value = the referenced state;
- increment = (target - initial value) / original_size;
- `Next()` adds one increment and returns the new value;
- destructor writes the last consumed value back to the referenced state.

Importantly, it does not force the state to the target at destruction. If a
caller invokes `Next()` fewer than `original_size` times, the stored value
remains short of the target. A replacement must preserve this detail where
the call site conditionally consumes interpolator steps.

## 1. String block-time cursor

`String::ProcessInternal()` has four parameter trajectories:
- delay (`delay_`);
- clamped position (`clamped_position_`);
- dispersion (`previous_dispersion_`);
- damping compensation (`previous_damping_compensation_`).

The first three are consumed together only when `src_phase_ > 1.0f`; the
damping-compensation cursor is consumed in that same conditional path outside
MIC_W builds. In the normal-frequency case this is generally once per sample.
In the low-frequency fallback, the delay-line source phase may wrap less
often, so fewer cursor steps are consumed than the audio sample count.

Recommended design:
1. Add a small persistent cursor state per String parameter: current value,
   increment, and active block generation (or an equivalent initialized flag).
2. At the beginning of the original Part block, initialize each cursor once
   using the original Part block sample count, not the first segment length.
3. On each source-phase wrap, consume exactly one step from each cursor that
   the existing code currently advances there.
4. Keep cursor state alive across all event spans in the block.
5. At the next original Part block, initialize the next trajectory from the
   state left by the previous block, matching ParameterInterpolator's
   destructor semantics.
6. Do not consume a cursor step merely because a segment ended.

This preserves both ordinary operation and the low-frequency case where
interpolation step count differs from sample count.

### String damping filter

`DampingFilter::Configure(damping, brightness, size)` derives its increments
from `1 / size`; `Process()` advances these increments on every processed
sample. Calling Configure at every segment boundary changes the slope.

Add a block-level configure operation, called once per original Part block,
that sets the increments using the original block size. Process all spans
without reconfiguring. Preserve its x/x__ history and brightness/damping
accumulators across spans. If a parameter is intended to change at an event
offset, that requires a separately specified event-time trajectory; it must
not be smuggled in by restarting Configure with the remaining segment length.

The String IIR SVF coefficient update is immediate, not internally ramped.
Keep its update cadence explicit: one update per original block for ordinary
patch controls, or an intentional coefficient step at the exact event offset
for a parameter whose contract is event-time.

## 2. String frequency glide

The Part currently calls `String::set_frequency(frequency, glide)` once per
string render call, i.e. once per original block. It performs one
coefficient-weighted update:
`frequency += glide * (target - frequency)`.

Do not call this once per event span. That would make glide speed depend on
event density.

For legacy block-level pitch changes, perform exactly one update per original
block, preserving the existing coefficient and order. For a newly supported
mid-block pitch event, define explicit semantics before implementation:
- either make frequency a sample-time smoothed value with a derived per-sample
  coefficient, so elapsed samples—not number of segments—determine glide; or
- apply one glide update at the event and hold the resulting frequency until
  the next defined update point.

The first option gives event-offset-independent smoothing but may differ from
legacy block-cadence output. The second preserves the old one-update primitive
but gives a stepped response. Choose and test deliberately; do not let the
number of spans choose the behaviour accidentally.

## 3. String LFO cadence

In `Part::ConfigureResonators()`, LFO frequency is scaled by
`kMaxBlockSize / kSampleRate`. In `RenderStringVoice()`, each relevant
LFO receives exactly one `Next()` per original Part block, before the string
sample loop.

This is a block-rate control modulation, not a sample-rate oscillator call.
For segmented rendering:
- call `Next()` once per assigned string per original Part block;
- retain that block's LFO value for every segment of that string;
- do not call `Next()` at each segment boundary;
- do not silently change the LFO frequency to sample-rate units unless
  deliberately redesigning the modulation and accepting a different sound.

The value may be cached in persistent per-string block state or prepared once
at the Part block boundary.

## 4. Resonator position trajectory

`Resonator::Process()` initializes
`ParameterInterpolator(&previous_position_, position_, size)` once for the
supplied call and consumes one step per processed sample.

For segmented rendering, the cursor must be initialized with the original
Part block size and consumed once per sample across all spans. Unlike String's
delay/position cursors, Resonator position advances for every sample in the
span. Preserve the original previous-position state between blocks.

The resonator modal filter coefficients are recomputed from the current
frequency/structure/brightness/damping before its sample loop. They are not
internally ramped by the SVF. Decide whether ordinary patch controls remain
block-rate (recommended for compatibility) and whether event-time pitch
changes recompute coefficients at their exact offset. If coefficients change
mid-block, test the intended discrete transition and filter-state continuity.

## 5. FMVoice parameter trajectories

`FMVoice::Process()` constructs four block-sized interpolators:
- carrier increment;
- modulator increment;
- brightness;
- feedback amount.

The per-sample loop consumes one value from each, so each cursor must advance
once per rendered sample, regardless of segment boundaries. The FM phase,
envelope, follower, previous sample, gain and FM amount states already persist
between calls.

Recommended approach: initialize the four cursors at the original block
boundary with the original Part block length; each FM segment consumes the
next cursor values. Triggering the internal envelope at an event boundary
remains separate from these parameter cursors.

If event-time changes to carrier/modulator targets are supported, define
whether the current block trajectory is replaced at that sample or whether
the new target starts on the next block. A replacement cursor must begin from
the value at the event sample and use an explicitly chosen remaining-sample
ramp. Test exact sample ordering.

## 6. Generic cursor contract

A shared helper may be useful, but it must not accidentally change call-site
semantics. A suitable minimal contract is:

- `BeginBlock(start, target, block_samples)`: set current=start and
  increment=(target-start)/block_samples.
- `Next()`: current += increment; return current.
- no implicit final snap to target;
- no reset on a segment boundary;
- cursor lifetime spans all segments for one original block;
- the caller controls when Next is consumed, preserving conditional call
  sites such as String's source-phase wrap;
- new block initialization uses the state actually left by the prior block.

Do not store an array of all interpolated samples: a cursor is bounded O(1)
state and avoids extra RAM. Do not copy a large Part or transaction to the
stack.

## 7. Required differential tests

For each helper and each retained model, compare a single full-block render
against segmented rendering with the same block-level controls and no
mid-block control changes. Use multiple segment partitions, including
one-sample segments and uneven boundaries, and require matching output and
persistent state within the established floating-point tolerance.

Specific tests:
- String normal pitch: several segment splits, same cursor step count and
  output.
- String low-frequency fallback: force `src_ratio < 1`; verify cursor steps
  occur only on source-phase wraps and match unsplit state.
- DampingFilter: configure once for full block; split Process calls and compare
  output plus x/x__/brightness/damping state.
- String frequency glide: prove one update per original block, independent of
  segment count.
- String LFO: prove one `Next()` per original block, independent of segment
  count.
- Resonator: compare position cursor and resonator filter state across splits.
- FMVoice: compare all four interpolation trajectories, phases, envelope and
  output across splits.
- Event-time parameter changes: separate tests for the chosen new semantics;
  do not compare them to legacy full-block behaviour where semantics
  intentionally differ.
- Zero-length segments must never be passed to DSP helpers.

## Readiness

The exact stmlib helper blobs used by FM-1 match the audited upstream helper
blobs, despite different submodule commit IDs. The cursor design is therefore
grounded in the FM-1 pinned `ParameterInterpolator` implementation.

This document does not establish target CPU cost, target RAM/stack cost, or
bit-equivalence from a compiled segmented implementation. Those still require
implementation and host/target validation. Production consumer connection
remains blocked until the producer call sites are live and the DSP/event tests
pass.


## Applicability note from the sample-event overlay audit

The cursor design above is a safeguard for a future implementation that
actually splits the corresponding DSP helper's Process call. The current
project overlay avoids that for the primary model paths:

- FMVoice trigger events are inserted into the original full-block FMVoice
  sample loop, so its four ParameterInterpolator instances remain full-block.
- String::Process still runs once for the full block. Its interpolation,
  damping-filter configure, frequency glide and once-per-block LFO cadence
  are unchanged.
- Resonator frequency events are inserted into one full-block sample loop;
  its position interpolator retains the original full-block denominator.
- Plucker is the current span-rendered helper. It has no block-size-based
  ParameterInterpolator; its comb, noise and SVF state persist across spans,
  and split-reference equivalence is covered by
  `tests/rings_plucker_event_cursor_test.cc`.

Therefore do not implement the persistent cursor machinery as an independent
change merely because the design exists. First preserve and test the current
model-specific strategy. Revisit the cursor machinery only if a future change
splits String::Process, FMVoice::Process, or Resonator::Process into separate
segment calls.
