# Rings owner-aware DSP renderer contract

Status: an additive owner-addressed Part renderer and production per-lane tail-energy query are implemented. Host run #915 passed the complete host harness, including owner rendering and natural-tail-drain tests for all five models. PI32v2 compile-only run #22 passed both the normal float-delay production path and the separate compact-delay diagnostic. It is not enablement-ready: global T1/T3 strum actions are currently rejected, and reset-before-note-on clears a stolen lane at the start of its containing block rather than at the event offset. The legacy no-command path remains unchanged.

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
- `reset_before_note_on` is legal only on a NOTE_ON member of a complete note-group batch. The current implementation calls lane-local `ResetVoice(voice)` before rendering the containing block, then keeps that lane's input gate closed until the NOTE_ON sample. This truncates the stolen tail earlier than the exact event offset; sample-exact reset timing remains to be implemented.
- A raw global STRUM action is a producer-side trigger, not a command to retrigger all active DSP lanes. The original Rings-style behaviour is to allocate a **new note voice** at the trigger sample, while previous resonators continue their natural tails.
- The producer must resolve the current Marbles pitch at that sample and pass the trigger through the shared group allocator. It must prefer a genuinely drained lane; if none exists, it deliberately steals the oldest lane and marks that NOTE_ON with `reset_before_note_on`.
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
6. `reset_before_note_on` currently resets the selected lane before rendering the containing block, then keeps its input gate closed until the exact NOTE_ON sample. This is lane-local but may truncate the previous tail early.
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

The transaction consumer and lane dispatcher preflight state and preserve stable same-sample order. The Part owner renderer routes NOTE_ON/OFF/RETRIGGER to explicit lanes across all five models. Host run #915 passed the polyphony-two owner regression and natural tail-drain tests, including exact pre-event silence, independent output, release tails, retrigger, lane-local reset, malformed-schedule atomicity, and measured tail decay. PI32v2 compile-only run #22 passed the normal float-delay production path and compact memory diagnostic. The float-delay Part size probe reports 110,872 bytes versus 110,452 bytes for untouched upstream Part (+420 bytes); the compact 61,784-byte result is diagnostic only. Global T1/T3 strum routing and sample-exact stolen-tail reset remain open. Chat 3 should use the new Part API and tail query, but must not enable T1/T3 strums until routing is resolved.
