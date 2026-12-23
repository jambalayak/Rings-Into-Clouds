# Rings owner-aware DSP renderer contract

Status: the additive owner-addressed Part renderer, production per-lane tail-energy query, and sample-positioned stolen-lane reset are implemented. Host run #988 passed the complete 83-step host harness and five-model reset regression: pre-event output is preserved, the other lane remains unchanged even with internal excitation after old Plucker bursts drain, post-event state is replaced, and duplicate same-lane reset markers are rejected atomically. PI32v2 compile-only run #35 passed the production DSP overlay set, including lane-local random streams. Global T1/T3 strum actions remain producer-side work and are still rejected by the owner-command renderer. The legacy no-command path remains unchanged.

## Command batches

The transaction consumer emits a contiguous batch for each transaction action. Every `VoiceCommand` carries:

- `sample_offset`: exact sample in the current DSP block.
- `batch_kind`: note group, strum, release-all, or MIDI bulk release.
- `batch_index` / `batch_count`: zero-based member index and complete action cardinality.
- Existing owner, source, voice, pitch, velocity, and trigger-mask fields.

A chord NOTE_ON/OFF/RETRIGGER is one `kVoiceBatchNoteGroup` batch. All members share sample offset, command kind, owner and source; voices are distinct. A batch is complete or rejected. The renderer must not apply one chord member, render a sample, and then apply the next.

Release-all and MIDI bulk-release batches may contain several different owners, but still represent one same-sample release action. T1/T3 strum remains a single-command batch.

## Required production Part interface

The production adapter must expose an additive owner/lane-addressed entry point. A suitable shape is:

```cpp
bool Part::ProcessWithVoiceCommands(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    const ric::rings_event::LaneCommandSchedule& schedule);
```

The Part also exposes production tail queries:

```cpp
double Part::VoiceTailEnergy(int32_t voice) const;
bool Part::VoiceTailDrained(int32_t voice) const;
```

`VoiceTailEnergy` includes the lane's filter/resonator histories and stored delay-line samples. Delay-line energy is maintained incrementally. `VoiceTailDrained` is true only when the lane has no owner, no pending Plucker excitation, and the state-energy sum is at or below `1.0e-10`. The audio consumer should query this after rendering and pass a drained lane to `GroupAllocatorMarkTailDrained()`; the Part query does not mutate allocator state.

The implementation accepts a prebuilt `LaneCommandSchedule`, revalidates its merged cursor and lane indexes, and keeps the old `Process()` path unchanged. The semantics below remain mandatory; the current implementation has the explicit limitations recorded above.

- Every NOTE_ON, NOTE_OFF and RETRIGGER names its destination `voice` explicitly. The adapter must never infer the destination from `active_voice_`, `step_counter_`, or legacy strum rotation.
- Validate the complete command list before mutating DSP state: voice range, sample offsets, stable ordering, command-kind fields, finite pitch/velocity values, batch boundaries, and reset-marker legality. Reject the entire call atomically on malformed input.
- At a shared sample offset, apply each complete note-group batch before rendering that sample. A chord is therefore simultaneous at the sample level, regardless of member order.
- A NOTE_ON updates only the named lane's note/frequency state and excites only that lane. It must not overwrite another lane's note or excitation state.
- A RETRIGGER affects only the named lane and must preserve its lane ownership. A NOTE_OFF releases only the named lane's logical gate; it must not change damping or clear resonator state.
- `reset_before_note_on` is legal only on a NOTE_ON member of a complete note-group batch. The renderer preserves the old lane's input gate and audio through all samples before the marker, then resets that lane's model-specific DSP histories at the exact event sample before applying the new NOTE_ON. The reset is lane-local and does not split String processing into event spans. The
per-string modulation LFO phase remains continuous as a control oscillator.
- A raw global STRUM action is a producer-side trigger, not a command to retrigger all active DSP lanes. The original Rings-style behaviour is to allocate a **new note voice** at the trigger sample, while previous resonators continue their natural tails.
- The producer must resolve the current Marbles pitch at that sample and pass the trigger through the shared group allocator. It must prefer a genuinely drained lane; if none exists, it may deliberately steal the oldest eligible released-but-still-ringing lane (unowned, tail-active, and retaining a valid allocation age) and mark that replacement NOTE_ON with `reset_before_note_on`. A lane with a still-held logical owner is never a steal candidate; if every lane is held and none is drained, allocation rejects atomically.
- The producer then emits an ordinary lane-addressed NOTE_ON for the allocated lane. Because a Marbles strum is a one-shot excitation rather than a held MIDI key, it must also close that logical owner at the same sample (an ordered NOTE_OFF after the NOTE_ON); this frees ownership while the DSP tail remains unavailable until `VoiceTailDrained()` confirms it has drained.
- The renderer continues to reject raw global STRUM commands. No lane is guessed from `active_voice_`, and no existing lane is retriggered by a global T1/T3 gesture.
- Chat 2 owns the producer-side expansion because it owns the transaction cursor and `GroupAllocatorState`; Chat 1 owns the lane DSP rendering, reset and tail measurement. The audio consumer must call `GroupAllocatorMarkTailDrained()` only after the Part query confirms the lane is drained.
- The no-command path must remain equivalent to the existing full-block processing path for legacy callers until the owner-aware adapter is explicitly enabled.

## Per-model rendering requirements

- **Modal:** preserve one continuous resonator and excitation-filter state per lane. A lane event must inject its excitation at the requested sample without using the global active-voice selector. Render each resonator continuously for the whole block.
- **FM Voice:** dispatch the sample-positioned envelope trigger to the named `fm_voice_[voice]` instance. Other FM lanes must retain their envelope and feedback state.
- **Sympathetic String, Inharmonic String and Quantized Sympathetic Strings:** trigger the named lane's Plucker and keep its String delay/filter/DC/bridge state and sympathetic feedback scratch lane-local. Each String instance must process its full block without event-span splitting.
- All five models must support independent overlapping NOTE_ON, NOTE_OFF, retrigger and natural tail rendering at polyphony greater than one. A test at polyphony one is not evidence of independent voices.

## Renderer consumption

1. Build and validate the complete transaction and command schedule before changing DSP state. The Part method dry-runs the merged cursor and verifies that the ordered stream matches its per-lane indexes.
2. The Part method builds per-lane input gates and sample-positioned frequency/trigger events from the validated schedule. Chord members are routed to separate lane DSP instances at their shared sample offsets; no legacy active-voice rotation is used.
3. Malformed metadata, invalid ownership transitions, invalid pitch, or unsupported global strum actions are rejected before DSP or output state is changed.
4. Render every voice continuously through the full block. String instances are never split into event spans. Do not call the legacy full-block `Part::Process()` once per event or chord member.
5. NOTE_OFF releases logical ownership and closes only that lane's input gate without changing damping or clearing resonator state. The DSP continues rendering its natural tail.
6. `reset_before_note_on` is applied at the exact NOTE_ON sample. The old owner renders normally before that sample; the renderer then clears the selected lane's excitation/resonator histories and opens the new owner's input gate at that same sample.
7. Global T1/T3 STRUM commands are rejected until their lane-routing semantics are resolved.
8. After each rendered block, the audio consumer can query `VoiceTailDrained(voice)` and report drained lanes to the allocator. This is based on pre-mix lane state, not the final mixed output.
9. Preserve the existing full-block output accumulation, limiter, and reverb boundaries. The product keeps the five Rings models and external reverb/effects path.

## Required owner-routing regression

The host regression must deliberately target a destination lane that differs from the next lane selected by legacy active-voice rotation. For each of the five models at polyphony two or greater, it must:

- Trigger lane A, then trigger lane B at a known nonzero sample offset while A remains active.
- Prove B receives the new excitation and note while A retains its prior note and state.
- Prove both lanes continue rendering after the event and overlap audibly/nonzero in their pre-mix lane outputs.
- Release A while B remains held, then verify A's tail continues and B is unaffected.
- Retrigger B and verify A's tail/state is not reset.
- Exercise explicit steal/reset and prove only the selected lane is reset.
- Verify malformed command/batch input is rejected atomically with no DSP-state mutation.
- For String-family models, verify each lane's feedback scratch and full-block delay processing remain independent.
- For FM Voice, verify each lane's envelope trigger and release state independently.

Tail-drain tests observe lane-local pre-mix DSP state, including stored delay-line energy, not the final mixed output. Host run #915 passed natural drain tests for all five models and verified that an owner-active lane is never reported drained. The allocator must still consume the Part's drained result and call `GroupAllocatorMarkTailDrained()` in the audio integration.

## Bounded limits

- A note group contains at most four pitches.
- A DSP action batch contains at most four commands (polyphony is four).
- The merged lane schedule remains bounded at 64 commands per block.
- Existing transaction source capacities and the two-action T1/T3 strum limit are unchanged.
- Batch metadata is validated before a schedule is committed; incomplete batches and mixed-owner chord batches are rejected.

## Verification boundary

The transaction consumer and lane dispatcher preflight state and preserve stable same-sample order. The Part owner renderer routes NOTE_ON/OFF/RETRIGGER to explicit lanes across all five models. Host run #988 passed the complete 83-step host harness, including the polyphony-two owner regression, natural tail-drain tests, and the sample-positioned steal regression. The reset test proves exact pre-event continuity, unaffected output on the other lane after the old Plucker bursts have drained, a changed selected-lane state after the reset sample, and atomic rejection of duplicate same-lane reset markers. It exercises internal excitation and confirms per-lane random streams prevent Plucker/dispersion noise from perturbing another lane. The C ABI event bridge, owner-command reset checks for all five models, and streaming bridge also passed in that run. PI32v2 compile-only run #35 passed the normal production DSP overlay path; no firmware link, package, release, or installation was performed. The float-delay Part size probe reports 110,892 bytes versus 110,452 bytes for untouched upstream Part (+440 bytes); the compact 61,784-byte result is diagnostic only. Global T1/T3 strum producer routing remains open. Chat 3 may now use the sample-positioned reset semantics and tail query, but must not enable T1/T3 strums until producer-side routing is available.
