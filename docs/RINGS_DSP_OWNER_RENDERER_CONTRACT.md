# Rings owner-aware DSP renderer contract

Status: bounded command batches are implemented and host-tested by the branch workflow; the production DSP renderer is not yet connected. This document is a contract, not an enablement switch.

## Command batches

The transaction consumer emits a contiguous batch for each transaction action. Every `VoiceCommand` carries:

- `sample_offset`: exact sample in the current DSP block.
- `batch_kind`: note group, strum, release-all, or MIDI bulk release.
- `batch_index` / `batch_count`: zero-based member index and complete action cardinality.
- Existing owner, source, voice, pitch, velocity, and trigger-mask fields.

A chord NOTE_ON/OFF/RETRIGGER is one `kVoiceBatchNoteGroup` batch. All members share sample offset, command kind, owner and source; voices are distinct. A batch is complete or rejected. The renderer must not apply one chord member, render a sample, and then apply the next.

Release-all and MIDI bulk-release batches may contain several different owners, but still represent one same-sample release action. T1/T3 strum remains a single-command batch.

## Renderer consumption

1. Build and validate the complete transaction and command schedule before changing DSP state.
2. At each sample offset, call `ConsumeLaneCommandBatchAtSample()` repeatedly until it reports no command at that sample.
3. Apply every member of each returned batch to the owner/lane state before rendering that sample.
4. On insufficient batch capacity, malformed metadata, or skipped sample offset, fail closed without advancing the cursor or partially applying the batch.
5. Render every voice continuously through the full block. Do not call the legacy full-block `Part::Process()` once per event or chord member.
6. NOTE_OFF releases logical ownership and starts the model-specific release behavior; it does not mark a lane drained. Reuse remains gated by independent measured DSP tail state.
7. Preserve the existing full-block output accumulation, limiter, and reverb boundaries. The product keeps the five Rings models and external reverb/effects path.

## Bounded limits

- A note group contains at most four pitches.
- A DSP action batch contains at most four commands (polyphony is four).
- The merged lane schedule remains bounded at 64 commands per block.
- Existing transaction source capacities and the two-action T1/T3 strum limit are unchanged.
- Batch metadata is validated before a schedule is committed; incomplete batches and mixed-owner chord batches are rejected.

## Verification boundary

The transaction consumer and lane dispatcher already preflight state and preserve stable same-sample order. The new batch cursor exposes an entire action atomically and leaves its cursor/output untouched on insufficient capacity. These properties do not prove audible polyphony: each Rings model still needs an owner-aware renderer with independent excitation, NOTE_OFF release, and measured-tail tests before Chat 3 may enable live playback.
