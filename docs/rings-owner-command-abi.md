# Rings owner-command C ABI

This is the additive owner-aware entry point for the pinned Rings DSP. It is
available on `feature/rings-dsp-polyphony` and is part of ABI version
`0x00010001` (1.1.0). Existing `ric_rings_process()` and strum entry points
remain unchanged.

## Render call

`ric_rings_process_voice_commands(performance, patch, input, out, aux, frames,
commands, command_count)`

- One Rings render chunk: 1–24 frames.
- At most 64 commands per chunk.
- Commands are globally ordered by nondecreasing `sample_offset`; offsets
  are relative to this chunk and must be less than `frames`.
- Kinds: 1 NOTE_ON, 2 NOTE_OFF, 3 RETRIGGER.
- Sources: 1 MIDI, 2 keyboard, 3 sequencer, 4 arpeggiator.
- Batch kinds: 1 note group, 2 strum, 3 release-all, 4 MIDI bulk release.
- Preserve complete batches and their `batch_index`, `batch_count`,
  `batch_kind` fields. Members of a batch share the sample offset and kind.
- `owner_id` identifies the logical key/note owner; `voice` is the allocator's
  explicit lane. Do not derive a lane from the legacy active-voice selector.
- `reset_before_note_on` is set only when the allocator deliberately steals
  the destination lane. Reserved bytes and `trigger_mask` must be zero.
- This entry point accepts lane-addressed commands only. A global T1/T3
  gesture must be expanded producer-side into a lane NOTE_ON followed by a
  same-sample NOTE_OFF, retaining the resonator tail after logical release.
- Return 0 on success, -1 on invalid pointers/state, malformed batches,
  ownership transitions, or unsupported values. Validation is performed
  before the renderer mutates DSP state or output buffers.

The command struct is 16 bytes: two 16-bit fields, ten 8-bit fields, and two
reserved bytes. Use the public `RIC_RINGS_ABI_*` constants rather than private
C++ enum definitions. No C++ DSP type is exposed through this interface.

## Tail hand-off

After rendering, the audio consumer may call:

- `ric_rings_voice_tail_energy(lane, &energy)`
- `ric_rings_voice_tail_drained(lane, &drained)`

Energy is a DSP-state sum-of-squares value. A lane is drained only when it has
no logical owner, no pending Plucker excitation (for String-family models),
and measured state energy is at or below `1.0e-10`. The query is read-only;
the consumer/allocator must mark a lane reusable only after drained is true.
A currently owned lane is never reported drained. Invalid lane/output pointer
or an uninitialised DSP returns -1.

The ABI bridge uses one bounded static schedule workspace and therefore
expects one serial Rings render caller; do not call it concurrently or
re-entrantly for multiple streams.

## Known limitation: stolen-lane reset timing

The current renderer records the stolen lane and resets its DSP state at the
**start of the containing render chunk**, while the replacement NOTE_ON is
still applied at its exact `sample_offset`. Consequently the old resonator
tail can be truncated before the requested steal sample. This revision does
**not** provide sample-exact voice-steal reset. The exact-sample reset work is
still outstanding across Modal, FM Voice, Inharmonic String, Sympathetic
String, and Quantized Sympathetic Strings. Do not treat this limitation as
resolved by the owner-command ABI.
