# Rings String pitch-event renderer design

Status: implementation specification; no DSP or firmware behavior changed.

Pinned source revisions:
- Rings: `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- stmlib: `d18def816c51d1da0c108236928b2bbd25c17481`

## Why the existing String API cannot be segmented

`String::ProcessInternal()` derives a block's delay, source ratio, damping coefficient, damping-filter cutoff and compensation from one `frequency_` snapshot. It then creates block-length `ParameterInterpolator` objects for delay, position, dispersion and damping compensation. `DampingFilter::Configure()` also establishes a block-length ramp. The sample loop consumes those ramps while advancing the delay lines, dispersion noise, damping filters, DC blocker, upsampler phase and output interpolation history.

Calling `String::Process()` once per event-delimited span is not equivalent to one continuous block: each call recomputes targets and ramps over a shorter duration, changes the delay trajectory, and changes when frequency-dependent filter coefficients are installed. It does preserve object state, but it does not preserve the original block's parameter trajectory.

## Required event contract

Add an additive, product-owned API to the generated String source overlay:

- Input is one original block, plus a bounded, strictly increasing array of `{sample_offset, frequency, glide}` events. `frequency` is the target normalized frequency; `glide` is the per-string coefficient used by the existing two-argument `String::set_frequency()`.
- Validate the complete array before changing String state or output.
- Offsets are in `[0, size)`; frequencies must be finite and in the same normalized cycles/sample units accepted by `String::set_frequency()`.
- At an event sample, install the new frequency-dependent targets before processing that sample.
- Keep the existing `Process()` path unchanged for zero events. The zero-event path must remain bit-identical.
- Keep one continuous String instance. Do not reset or reconstruct delay lines, filters, dispersion state, DC blocker, src phase, or output interpolation samples.

## Continuous cursor implementation

The event path must be a single sample loop, not a loop over calls to `Process()`.

1. Initialize the same block-level parameter targets as the upstream implementation.
2. Represent each existing `ParameterInterpolator` ramp with an equivalent local value and increment. The update order must match upstream exactly: increment first, then consume the value. This permits a pitch event to retarget the delay and damping-compensation ramps from their current values over the remaining samples without restarting any DSP state.
3. Keep position and dispersion ramps on their original block trajectory; pitch events do not reset those controls.
4. At each pitch event, first apply the existing per-string glide rule to the String's current `frequency_` (`frequency_ += glide * (target - frequency_)`). This matters because Part uses different glide coefficients for sympathetic strings. Then recompute the frequency-dependent targets from that resulting frequency using the same upstream equations and operation order: constrained delay, source ratio, RT60/damping coefficient, noise filter, damping cutoff, IIR cutoff and damping-compensation target.
5. Retarget delay and damping-compensation ramps from their current cursor values across the remaining block. Preserve `src_phase_`; a pitch event must not restart the low-frequency interpolation phase.
6. Reconfigure `DampingFilter` from its current internal damping/brightness values for the remaining span, using its existing `Configure()` semantics. Update IIR coefficients without resetting the SVF state.
7. Leave all per-sample dispersion-noise draws, delay-line reads/writes, DC blocking, and OUT/AUX crossfades in one uninterrupted sample loop. No event may consume or skip a random draw by changing loop structure.

The local cursor must be checked against the upstream `ParameterInterpolator::Next()` sequence for no-event blocks. Be careful that upstream `ParameterInterpolator` commits its final value to the referenced state in its destructor; the event implementation must commit the equivalent final cursor values exactly once on every successful return.

## Part-level integration

The Part event renderer must calculate per-voice base frequency from the scalar note timeline, tonic and FM offsets. For the Sympathetic and Quantized Sympathetic models, each pitch event must also recompute the complete derived string-frequency array using the existing chord/structure rules. Each String object receives its own frequency/glide cursor; its internal state remains continuous across events. Preserve the current per-string glide calculation: the primary string normally uses coefficient 1, while additional sympathetic strings derive glide from brightness.

T1/T2 articulation remains a separate event at the same sample boundary. The Part must preserve one NoteFilter update per original block and must not invoke the whole Part once per event. Coincident pitch and strum actions need a documented stable ordering, with the selected pitch applied before articulation at that sample.

## Required host verification

- Zero-event String output is bit-identical to the pinned legacy `String::Process()` for both dispersion-enabled and dispersion-disabled paths.
- Event at offset zero matches a reference block configured with the new frequency before processing, within an explicitly justified tolerance.
- A delayed event has no effect before its exact offset and changes the response from that sample onward.
- Multiple events preserve strictly ordered offsets and continuous delay/filter state.
- Test low-frequency upsampling (`src_ratio < 1`), normal ratio, clamped delay, and events at the last legal sample.
- Test both OUT and AUX, finite output, and deterministic random state.
- Test through Part for Inharmonic String, Sympathetic String and Quantized Sympathetic Strings at polyphonies 1, 2 and 4.
- Verify block-to-block equivalence when the same pitch target is held across adjacent blocks.
- Invalid events must be rejected before any output or DSP state changes.

This String cursor is only one model-level component. It does not complete Modal, FM Voice, Part-level event dispatch, the firmware C ABI, the production mixer route, or target CPU/memory verification. Keep engine ID 15 disabled until all five retained models and the full route pass their gates.


## Implementation checkpoint — 2026-12-21

The first continuous String cursor is now implemented as a product-owned overlay
(tools/apply_rings_string_frequency_cursor.py) against the pinned upstream
String implementation. The pinned Rings and stmlib submodules remain unchanged.

- String::ProcessWithFrequencyEvents() validates the full ordered event list
  before mutating state or output.
- Each event applies the upstream per-string glide rule, then retargets delay,
  FIR damping, IIR damping coefficients, and damping-compensation interpolation
  without splitting the sample loop or resetting delay/filter/random state.
- Retarget ramp lengths count actual source-sample crossings. This preserves
  upstream cursor cadence below the delay-line minimum-frequency threshold.
- The legacy no-event String::Process() path continues through the same
  original render math with a null event list.
- A Part-level ProcessWithPitchEvents() path now feeds the cursor for Modal,
  String, Sympathetic String, and Quantized Sympathetic String at polyphony 1.
  Modal uses the existing Resonator frequency-event cursor; the Part NoteFilter
  still updates once per original block.
- For the three String-based models, a combined Part pitch+strum timeline drives
  both the String frequency cursor and Plucker trigger cursor. A coincident
  strum uses the pitch event at that sample, with pitch ordered before strum.
- The C ABI exposes a pitch-only wrapper and a combined pitch/strum timeline.

Host regression coverage checks exact pre-event output continuity,
post-event response, malformed-timeline rejection, all three String-based Part
models, and C ABI validation. These are host tests, not hardware audio tests.

### Remaining limitations

- Part-level pitch events are currently restricted to one voice and the three
  String-based models.
- The C ABI pitch-event entry point is pitch-only and requires strum == 0;
  coincident pitch and T1/T2 events are not yet merged into one Part timeline.
- Modal and FM Voice still need Part-level pitch-event integration.
- The production FM-1 audio route remains disconnected. No target audio-quality,
  real-time performance, or hardware claim is made by these host tests.


### FM-1 target compile checkpoint

The target memory-diagnostic run on 2026-12-21 compiled the String cursor,
Part pitch-event renderer, and C ABI adapter with the pi32v2 toolchain. The
linker symbol report contains String::ProcessWithFrequencyEvents(),
Part::ProcessWithPitchEvents(), and ric_rings_process_pitch_events().

The diagnostic image was 617,376 B and exceeded the application XIP slot by
35,812 B. RAM .data+.bss was 59,468 B of 73,728 B (14,260 B free); POOL was
345,232 B of 368,640 B (23,408 B free). This is not a final firmware-fit
result. The report-only static estimate for fm1_alnk0_irq was 10,236 against
the existing 4,196 budget (+144%); it is not a cycle measurement. No target
budget baseline was changed.
