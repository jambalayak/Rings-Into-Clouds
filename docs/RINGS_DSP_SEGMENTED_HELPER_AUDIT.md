# Rings DSP Segmented-Rendering Helper Audit

Date: 2026-12-18
Pinned upstream: pichenettes/eurorack
Commit: 08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4

## Scope and conclusion

This is a source-level audit of the pinned Rings DSP implementation relevant to
rendering one voice in multiple event-bounded spans within one FM-1 audio block.
It is documentation only; no production DSP or producer-owned source is changed.

**Conclusion: the proposed segmentation architecture is still viable, but
calling the existing render helpers once per span is not behaviour-preserving.**
Several helpers define parameter motion in terms of the supplied span length,
and one Part-level oscillator is advanced once per helper call rather than once
per sample. Those behaviours must be explicitly separated from the span API
before arbitrary event offsets can be supported.

The upstream `stmlib/dsp/*` dependency files were not present at the pinned
repository paths exposed by GitHub's file endpoint during this pass. Therefore
this audit does not claim to have proven the internal segmentation behaviour
of `stmlib::Svf`, `ParameterInterpolator`, or `DCBlocker`. That dependency
audit remains open.

## Confirmed findings

### 1. String has multiple span-length-dependent ramps

In `rings/dsp/string.cc`, `String::ProcessInternal()` constructs
`ParameterInterpolator` instances for delay, clamped position, dispersion,
and damping compensation using the current `size`. It also calls
`fir_damping_filter_.Configure(damping_coefficient, brightness, size)`.

In `rings/dsp/string.h`, `DampingFilter::Configure()` derives its increments
from `1 / size`. Splitting one original block into multiple calls therefore
reinitializes these ramps at each boundary. The result is not equivalent to
one full-block call when the target parameters differ from the current
interpolation state.

Also, `String::set_frequency(frequency, coefficient)` applies one
coefficient-weighted update immediately. Existing Part code calls it once per
string render call. If the render call is made once per event span, frequency
glide advances once per span rather than once per original audio block. Move
this update to a deliberate block/event policy or make it sample-time based.

The String delay-line, damping-filter and DC state are persistent members, so
they can continue across spans. That persistence alone does not make the
parameter trajectory equivalent.

### 2. String-model LFO is advanced per render call

In `Part::RenderStringVoice()`, each string's
`lfo_[i].Next()` is called once before its sample loop. In the current design
that means once per voice per Part block. If the method is called for every
event span, LFO phase advances once per span; its rate then depends on event
density.

The LFO value or phase advancement must be made sample-time correct, or held
to the original once-per-block semantics deliberately. Do not leave
`Next()` inside a newly segmented call unchanged.

### 3. Resonator has a span-sized position ramp

In `rings/dsp/resonator.cc`, `Resonator::Process()` constructs
`ParameterInterpolator position(&previous_position_, position_, size)`.
The modal filters are configured by `ComputeFilters()` before the sample
loop, while position is interpolated over the supplied `size`.

A segmented implementation must preserve the intended block-level position
trajectory or intentionally define event-time parameter changes. Recreating
the interpolator for each span changes the ramp shape and completion time.

### 4. FMVoice has four span-sized parameter interpolators

In `rings/dsp/fm_voice.cc`, `FMVoice::Process()` creates interpolators for
carrier increment, modulator increment, brightness, and feedback amount,
each using the call's `size`. Phase, follower, envelope, previous-sample,
gain and FM amount state persist across calls.

The persistent oscillator/envelope state can advance continuously across
spans, but the four interpolated parameter trajectories are recalculated for
each span. A correct event renderer must preserve the original block ramp
across spans or use explicit sample-time parameter trajectories.

### 5. Plucker trigger is naturally boundary-triggerable, with an SVF caveat

In `rings/dsp/plucker.h`, `Trigger()` updates persistent burst duration,
comb period/gain and SVF cutoff. `Process()` consumes
`remaining_samples_` sample by sample and advances the comb delay line; a
trigger applied immediately before the segment beginning at its event offset
therefore gives the burst the correct sample start, provided the voice is
processed continuously and exactly once per sample.

However, the internal SVF implementation is in the external stmlib dependency
and was not available at the audited repository path. Its cutoff-update and
segment behaviour must be verified before claiming full equivalence.

### 6. Modal and FM trigger APIs are event-boundary friendly

The Modal pulse is inserted at index zero of the supplied input span in
`Part::RenderModalVoice()`. If and only if the span begins exactly at the
event sample, this is the correct location. The trigger must be consumed once
and must not be reinserted at subsequent segment starts.

`FMVoice::TriggerInternalEnvelope()` sets persistent envelope state. Calling
it immediately before processing the span that begins at the event sample
preserves the trigger boundary. The subsequent FMVoice parameter-ramp caveat
still applies.

### 7. Part-wide state must remain outside the per-voice span loop

The existing `Part::Process()` performs `note_filter_.Process()` once per
block, advances note/active voice state, clears full-block outputs, renders
voices, then performs optional reverb and limiter once. Re-running these
operations for each event span would change semantics.

The existing `NoteFilter` is Part-wide and contains median history, adaptive
coefficients and a delayed stable-note line. It cannot represent four
independent simultaneous note trajectories. A replacement pitch/owner filter
must be per voice or use an explicitly specified direct event-pitch policy.

Keep the public Part call, input/output boundary, transaction validation,
reverb and limiter at full-block scope.

## Implementation requirements derived from the audit

1. Define a block-time parameter trajectory for each parameter that currently
   uses `ParameterInterpolator(..., size)`. Each span must evaluate the same
   trajectory at its absolute block offsets; it must not restart a ramp.
2. Convert String frequency glide to an explicit sample-time or block-time
   update independent of the number of spans.
3. Advance each string LFO according to elapsed samples, not number of spans.
4. Preserve the Resonator position trajectory across spans.
5. Preserve FMVoice carrier/modulator/brightness/feedback trajectories across
   spans while retaining its persistent phase/envelope/follower state.
6. Apply Modal pulse, FM envelope and Plucker trigger exactly at the event
   boundary, then process the voice continuously through the rest of the block.
7. Compare the exact stmlib submodule revision in the FM-1 checkout with the
   audited upstream revision; re-audit if it differs before implementing the
   span adapter.
8. Add differential tests: one full-block render versus equivalent segmented
   renders with no events and with parameter changes at chosen offsets. Compare
   output and persistent state for all five retained models. Where event-time
   changes intentionally differ from a full-block parameter ramp, test the
   specified new semantics instead of claiming bit identity.
9. Continue advancing each held or tailing voice for every sample. Do not
   reset a resonator or string on logical note-off.

## What is not established yet

- Whether the FM-1 checkout uses the exact same stmlib submodule revision or
  carries local modifications to the audited helpers.
- Target CPU cost and stack high-water mark for a segmented implementation.
- Differential output/state results for the proposed span adapter.

These remain blockers to implementing or approving arbitrary-span DSP calls.
They are not reasons to fall back to repeated whole-Part calls or one-sample
Part processing.

## Source files inspected

- `rings/dsp/part.h`
- `rings/dsp/part.cc`
- `rings/dsp/string.h`
- `rings/dsp/string.cc`
- `rings/dsp/resonator.h`
- `rings/dsp/resonator.cc`
- `rings/dsp/fm_voice.h`
- `rings/dsp/fm_voice.cc`
- `rings/dsp/plucker.h`
- `rings/dsp/note_filter.h`
- `rings/dsp/dsp.h`


## Follow-up: pinned stmlib submodule resolved

The Rings repository pins stmlib as a Git submodule. The exact submodule
revision recorded by the pinned eurorack commit is:

- Repository: `pichenettes/stmlib`
- Upstream eurorack's stmlib pointer: `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`
- FM-1 branch's stmlib pointer: `d18def816c51d1da0c108236928b2bbd25c17481`

The following dependency files were then inspected at that exact revision:
`dsp/filter.h`, `dsp/parameter_interpolator.h`, and `dsp/dsp.h`.
This resolves the earlier path-availability limitation for the core SVF and
parameter-interpolator contracts.

### Confirmed stmlib contracts

- `ParameterInterpolator::Init(state, target, size)` sets
  `increment = (target - *state) / size`. Each `Next()` advances by that
  increment, and the destructor writes the final value back to the referenced
  state. Reconstructing it for each shorter span therefore changes the
  trajectory and reaches the target sooner than a single full-block
  interpolation. The span adapter must instead carry the original block
  increment and evaluate it at the span's absolute sample position, or use a
  persistent interpolation cursor.
- `Svf::Process(..., size)` advances its two internal integrator states once
  per input sample and writes them back after the loop. The loop itself has no
  block-size-dependent state or hidden block counter. Splitting a call while
  preserving coefficients and processing every sample exactly once is
  state-continuous.
- `Svf::set_f_q()` immediately replaces filter coefficients; it does not
  perform an internal ramp. Calls that set coefficients at each span boundary
  will create discrete coefficient changes at those boundaries. If that is
  intended for event-time parameters it is valid, but it is not equivalent to
  a single block-level coefficient update made before the full block.
- `DCBlocker::Process()` similarly carries its x/y states across calls and
  advances once per sample. With unchanged pole and contiguous input, splitting
  the call is state-continuous.
- The inspected `Svf` API accepts arbitrary `size` values; no fixed
  `kMaxBlockSize` dependency appears in its processing loop.

### Updated readiness assessment

The generic SVF/DC-blocker processing loops are not themselves blockers to
segmented calls. The blockers are the Rings-level block-sized interpolators,
the per-call String frequency glide, and the per-call String LFO advancement
described above, plus the need to define event-time coefficient changes
precisely.

The FM-1 branch does not use the same stmlib commit SHA as the pinned upstream
eurorack repository. However, the three inspected files have identical Git
blob SHAs at both commits: `filter.h` =
`46b411d2529839dc4f947274e323c07c3359e036`,
`parameter_interpolator.h` =
`e213b040138f80b08424bc30f0f1ffb02ae20260`, and `dsp.h` =
`0d6bcec315f5a4a31bc495d4f419937594c59c28`. Thus the exact helper contracts
described above are confirmed identical for the FM-1 branch's pinned stmlib
files, despite the different submodule commit IDs.
