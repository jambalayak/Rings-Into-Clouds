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

## Sample-positioned stolen-lane reset

`reset_before_note_on` marks an allocator-confirmed steal and is legal only
on a lane-addressed NOTE_ON. The Part renderer preserves the old lane's
rendering and input gate up to the command's exact `sample_offset`. At that
sample it resets the selected lane's audio history, closes the old logical
gate, and applies the new NOTE_ON. The reset does not affect any other lane.

The reset is handled inside each model's processing timeline:

- Modal resets the lane excitation filter and resonator mode histories.
- FM Voice resets oscillator, envelope, feedback and follower histories.
- Inharmonic String and both Sympathetic String models reset their delay,
  damping, DC-blocker and bridge histories inside the uninterrupted full-block
  String render.
- Plucker comb/filter history is cleared at the same event before the new
  excitation. The per-string modulation LFO phase is intentionally preserved as a
continuous control oscillator; it is not part of the resonator tail history.
The owner renderer also keeps independent Plucker/dispersion random streams per
lane, preserving each stream across steals so one lane's new noise burst cannot
shift another lane's output.

Only one reset marker per lane is accepted in a render chunk. Reset markers
outside NOTE_ON commands and duplicate same-lane reset markers are rejected
during preflight, before DSP state or output buffers change. A NOTE_OFF without
a reset marker still releases only logical ownership; its resonator tail
continues naturally.
