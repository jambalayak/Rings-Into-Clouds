# Rings owner-aware DSP renderer contract

Status: an additive owner-addressed Part renderer is implemented; the complete host harness passed in run #904 and the PI32v2 compile-only audit passed in run #5. The five-model polyphony-two regression covers sample-exact NOTE_ON boundaries, independent output, release tails, retrigger, explicit lane reset and atomic malformed-schedule rejection. It is not enablement-ready: global T1/T3 strum actions are currently rejected, reset-before-note-on clears a stolen lane at the start of its containing block rather than at the event offset, and production per-lane tail measurement is still missing. The legacy no-command path remains unchanged.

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

The implementation accepts a prebuilt `LaneCommandSchedule`, revalidates its merged cursor and lane indexes, and keeps the old `Process()` path unchanged. The semantics below remain mandatory; the current implementation has the explicit limitations recorded above.

- Every NOTE_ON, NOTE_OFF and RETRIGGER names its destination `voice` explicitly. The adapter must never infer the destination from `active_voice_`, `step_counter_`, or legacy strum rotation.
- Validate the complete command list before mutating DSP state: voice range, sample offsets, stable ordering, command-kind fields, finite pitch/velocity values, batch boundaries, and reset-marker legality. Reject the entire call atomically on malformed input.
- At a shared sample offset, apply each complete note-group batch before rendering that sample. A chord is therefore simultaneous at the sample level, regardless of member order.
- A NOTE_ON updates only the named lane's note/frequency state and excites only that lane. It must not overwrite another lane's note or excitation state.
- A RETRIGGER affects only the named lane and must preserve its lane ownership. A NOTE_OFF releases only the named lane's logical gate; it must not change damping or clear resonator state.
- `reset_before_note_on` is legal only on a NOTE_ON member of a complete note-group batch. The current implementation calls lane-local `ResetVoice(voice)` before rendering the containing block, then keeps that lane's input gate closed until the NOTE_ON sample. This truncates the stolen tail earlier than the exact event offset; sample-exact reset timing remains to be implemented.
- Global STRUM actions are currently rejected by `ProcessWithVoiceCommands`; no lane is guessed from `active_voice_`. T1/T3 routing must be resolved before Marbles strum actions can use this entry point.
- The no-command path must remain equivalent to the existing full-block processing path for legacy callers until the owner-aware adapter is explicitly enabled.

## Per-model rendering requirements

- **Modal:** preserve one continuous resonator and excitation-filter state per lane. A lane event must inject its excitation at the requested sample without using the global active-voice selector. Render each resonator continuously for the whole block.
- **FM Voice:** dispatch the sample-positioned envelope trigger to the named `fm_voice_[voice]` instance. Other FM lanes must retain their envelope and feedback state.
- **Sympathetic String, Inharmonic String and Quantized Sympathetic Strings:** trigger the named lane's Plucker and keep its String delay/filter/DC/bridge state and sympathetic feedback scratch lane-local. Each String instance must process its full block without event-span splitting.
- All five models must support independent overlapping NOTE_ON, NOTE_OFF, retrigger and natural tail rendering at polyphony greater than one. A test at polyphony one is not evidence of independent voices.

## Renderer consumption

1. Build and validate the complete transaction and command schedule before changing DSP state.
2. At each sample offset, call `ConsumeLaneCommandBatchAtSample()` repeatedly until it reports no command at that sample.
3. Apply every member of each returned batch to the owner/lane state before rendering that sample.
4. On insufficient batch capacity, malformed metadata, or skipped sample offset, fail closed without advancing the cursor or partially applying the batch.
5. Render every voice continuously through the full block. Do not call the legacy full-block `Part::Process()` once per event or chord member.
6. NOTE_OFF releases logical ownership without changing the selected damping value. The DSP continues rendering the existing resonator naturally; NOTE_OFF does not mark a lane drained. Reuse of an unowned lane remains gated by independent measured DSP tail state.
7. If a complete new group cannot fit in genuinely free, drained lanes, the allocator explicitly steals the least-recently-triggered lane(s). The transaction consumer copies each stolen lane into `VoiceCommand.reset_before_note_on`; the lane dispatcher and Modal timeline preserve and validate that marker. The DSP adapter must call `Part::ResetVoice(voice)` before applying that NOTE_ON's excitation. Stealing may truncate that lane's old tail, but must never silently shorten damping or partially allocate a chord.
8. Preserve the existing full-block output accumulation, limiter, and reverb boundaries. The product keeps the five Rings models and external reverb/effects path.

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

Tail-drain tests must observe lane-local pre-mix DSP state/output, not the final mixed output. A global output becoming quiet is not proof that a particular lane has drained. Until a production per-lane tail measurement is implemented and tested for all five models, the allocator must not claim that tail-drain gating is complete.

## Bounded limits

- A note group contains at most four pitches.
- A DSP action batch contains at most four commands (polyphony is four).
- The merged lane schedule remains bounded at 64 commands per block.
- Existing transaction source capacities and the two-action T1/T3 strum limit are unchanged.
- Batch metadata is validated before a schedule is committed; incomplete batches and mixed-owner chord batches are rejected.

## Verification boundary

The transaction consumer and lane dispatcher already preflight state and preserve stable same-sample order. The host-testable note-group allocator preserves tails after NOTE_OFF, prefers drained lanes, and reports deliberate oldest-lane steals explicitly. The new batch cursor exposes an entire action atomically and leaves its cursor/output untouched on insufficient capacity. These properties do not prove audible polyphony: each Rings model still needs an owner-aware renderer with independent excitation, NOTE_OFF release, and measured-tail tests before Chat 3 may enable live playback.
