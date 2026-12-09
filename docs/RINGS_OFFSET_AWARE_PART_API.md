# Offset-aware Rings Part API design

Branch: `feature/marbles-complete-generator`

Pinned upstream reference: `pichenettes/eurorack`
revision `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`.

## Decision

The future API should be an additive method on `rings::Part`:

```cpp
struct StrumEvent {
  uint16_t sample_offset;
  uint8_t source_mask;  // bit 0 = T1, bit 1 = T2
};

bool ProcessWithStrumEvents(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    const StrumEvent* events,
    size_t event_count);
```

Keep the existing `Part::Process(...)` signature and behaviour unchanged. The new method must not implement timing by repeatedly calling `Part::Process` or `Strummer::Process`.

The maximum event count is two for the current T1/T2 contract. Events must be sorted, unique by sample offset, and carry a non-zero source mask containing only T1/T2 bits. Coincident T1/T2 events are represented by one event with both bits set: one physical Rings excitation, both source identities retained. This is deliberate because Rings currently has a single strum state and one active voice trigger, not two independent same-sample excitation inputs.

## Current host-overlay status

The additive host API accepts zero events and one event for the staged model
paths. It now also accepts two sorted, distinct offsets for **single-voice
Modal only**. Both impulses are inserted into one block input buffer, while
the excitation filter and resonator retain a single continuous block context.
The note filter advances once, and the current pitch transition occurs at the
first event. Polyphonic Modal and the other four models still reject two-event
requests before DSP state or output buffers are touched.

A single event may carry source mask `0x03` for coincident T1|T2. The host test
compares T1, T2, and T1|T2 against identical initial Modal state and fixed RNG
seeds; all produce the same single physical excitation while the combined
source identity remains represented in the event mask. This does not prove
support for two distinct events in one block.

## Why ordinary segment calls are not safe

The pinned source shows that splitting a block and calling existing DSP `Process` methods on each piece changes control-rate behaviour:

- `Part::Process` advances `NoteFilter` once per call and performs voice selection once per boolean strum.
- `Resonator::Process` recomputes resonator filters per call and creates its position interpolator over the supplied segment length. Restarting it for each segment restarts the interpolation ramp.
- `String::Process` configures its damping filter for the supplied segment length and creates delay, position, dispersion, and damping-compensation interpolators over that segment. Segment calls restart these ramps and change filter configuration cadence.
- The Plucker, FMVoice, Modal impulse and String excitation are currently triggered at the beginning of a call, not at an arbitrary sample offset.
- The limiter is sample-recursive, but should still run once over the final full output block to preserve its normal processing cadence.

Therefore, merely looping over event-delimited chunks and invoking existing methods is rejected. A correct implementation needs a block context whose control/interpolation state is initialised once and consumed continuously across event boundaries.

## Required processing phases

### 1. Validate and prepare once per block

- Validate `size`, event count, sorted offsets, range (`offset < size`), and source masks before touching DSP state.
- Preserve bypass behaviour: copy input to both outputs exactly as the legacy method does; do not trigger resonators while bypassed.
- Call `ConfigureResonators()` once.
- Call `NoteFilter::Process` exactly once for the whole block. If any valid strum event exists, use the block's pitch CV with the trigger edge semantics once, not once per event.
- Resolve the note value and voice allocation policy once for the block/event list. Each distinct event may advance the existing voice round-robin once, but the note filter and its delayed stable-note history must not advance per event.
- Set up block-wide parameter interpolation for every resonator, string, filter and model control.

### 2. Render continuously and dispatch events at exact samples

Use one persistent block render context with a monotonically increasing sample cursor. The renderer consumes samples in order and dispatches an event immediately before rendering the sample at its offset. State in resonators, strings, filters, oscillators, delay lines, pluckers and envelopes must never be reset at an event boundary.

The implementation may use internal range helpers, but those helpers must share the same block-wide interpolator/state cursor. They must not reconstruct an interpolator with the segment length.

### 3. Apply model-specific excitation

| Rings model | Existing trigger mechanism | Required offset-aware behaviour |
|---|---|---|
| Modal | Adds an impulse to `resonator_input_[0]` for active voice | Add the impulse at the event sample, before the Modal resonator consumes that sample |
| String | Calls `Plucker::Trigger(frequency, cutoff, position)` for active voice | Trigger the active voice's plucker at the event sample; noise burst begins on that sample |
| Sympathetic String | Same plucker trigger on active voice; other strings receive sympathetic energy | Trigger the main string at the event sample; preserve sympathetic feedback and all string state |
| FM Voice | Calls `TriggerInternalEnvelope()` for active voice | Set the internal envelope at the event sample, before FMVoice renders that sample |
| Quantized Sympathetic String | Uses the string path with chord-derived frequencies | Same event timing as Sympathetic String; do not change chord or quantisation state at the event boundary |

The firmware's approved five-model set is Modal, Sympathetic String, String, FM Voice and Quantized Sympathetic String. The upstream enum also contains other variants; they are outside this design's required test matrix.

### 4. Finish once per block

- Complete the full block render.
- Run the limiter once across the complete output buffers.
- Commit the final audio-owned state once.
- Do not publish mutable event arrays from the UI/main loop while the audio renderer is consuming them.

## Voice allocation and simultaneous-event semantics

- A distinct event at a later sample offset is a distinct strum and follows the existing active-voice rotation policy (including the odd-polyphony ping pattern).
- For polyphony one, later events retrigger the same active voice.
- T1 and T2 at the same offset are one physical excitation with source mask `T1|T2`; do not call the trigger twice at the same sample.
- T1 and T2 at different offsets are two separate events in sample order.
- T3 is not accepted by this API. It remains the Marbles master clock.
- The event source mask is retained for diagnostics/future per-source behaviour; the current Rings voice engine does not make T1 and T2 sound different.

## Required tests before any live integration

Tests must run against the actual pinned Rings C++ sources, not only a mock of the planner. For every one of the five models:

1. **No-event equivalence:** new API with zero events must be sample-identical to legacy `Part::Process` from equivalent initial state. This is the strongest guard against changed filter cadence or interpolation.
2. **Offset-zero equivalence:** one T1 event at offset zero must match the legacy `strum=true` path within a documented floating-point tolerance.
3. **Exact event placement:** use a deterministic excitation / diagnostic hook to prove the trigger is dispatched at the requested sample, not at the start of the block or one sample late.
4. **Two distinct offsets:** verify two events at different offsets are dispatched in order and each causes one excitation.
5. **Coincident sources:** T1|T2 at one offset dispatches exactly one physical excitation while retaining both source bits.
6. **Block boundaries:** offsets 0 and size-1 are accepted; offset size is rejected.
7. **Polyphony:** exercise 1, 2 and 4 voices; confirm voice rotation and no state reset.
8. **Bypass:** no event mutates model state while bypass is active; output matches legacy bypass.
9. **Parameter continuity:** compare event-free processing with the new renderer while parameters move across a block; verify ramps are not restarted at internal range boundaries.

Use fixed RNG seeds and identical initial DSP state for deterministic comparisons. Run host tests first, then target compiler build and memory/CPU measurements before any Harbor package. Do not use a diagnostic build as evidence of real-time safety.

## Current status and scope

The two-event Modal path is a project-owned host overlay applied by
`tools/apply_rings_event_api.py` against the pinned upstream Rings sources.
It is limited to single-voice Modal; polyphonic Modal, String, Sympathetic
String, FM Voice and Quantized Sympathetic String remain gated for two-event
blocks. There is no connection to `seq.c`, `mix_block`, the Rings firmware
ABI or the audio path. No target firmware build, Harbor package, merge or
release was made.
