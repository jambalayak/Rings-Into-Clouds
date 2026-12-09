# Marbles-to-Rings adapter: integration boundary review

Branch: `feature/marbles-complete-generator`

## Current state

The Marbles-to-Rings adapter is a pure, host-testable C model. It is not called by
`seq.c`, `mix_block`, or the C++ Rings ABI. No audio path is connected.

## Confirmed upstream Rings data contract

At pinned Rings source revision
`08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`:

- `rings::PerformanceState` contains four booleans
  (`strum`, `internal_exciter`, `internal_strum`, `internal_note`),
  three floats (`tonic`, `note`, `fm`) and an `int32_t chord`.
- `rings::Patch` contains exactly four floats:
  `structure`, `brightness`, `damping`, `position`.
- `Part::Process` receives references to those exact C++ types.
- `Part::Process` sends `performance_state.note` to `NoteFilter::Process`.
  The rendered frequency path combines note, tonic and FM. Note values are
  semitone/MIDI-note units (the NoteFilter initialises at 69.0).
- Patch values are normalised controls; the DSP formulas use them as 0..1
  quantities.

The C test structs in `marbles_rings_adapter.h` are intentionally only a
projection of the relevant fields. They are **not** layout-compatible with
`rings::PerformanceState` and must never be passed through the ABI's
`void *performance_state` argument. The eventual bridge must copy the full
C++ state, update selected fields, and preserve every other field.

## Trigger timing boundary

The current firmware calls `events_block(n)` once at the beginning of each
`mix_block(out, n)`. The audio ISR divides each 128-frame half-buffer into
`CTL`-sized blocks and calls `audio_block(..., CTL)` for each block.

Pinned Rings `Strummer::Process(in, size, PerformanceState*)` runs its onset
detector over the supplied block and writes one boolean `strum` value. It has
an inhibit counter; it does not accept a list of trigger offsets. Therefore:

- the current T1/T2 event collector preserves source identity and sample offsets;
- it is not yet a direct input format for `Strummer::Process`;
- calling Strummer once per normal block cannot preserve arbitrary intra-block
  T1/T2 timing;
- calling Strummer repeatedly on sub-blocks may change onset-detector and
  inhibit-counter behaviour and needs a separate test before adoption.

A later bridge should decide between segmented Strummer calls, a small explicit
sample-offset strum interface, or a different excitation scheduling method.
Do not merge simultaneous T1/T2 identities unless the chosen excitation model
can preserve their independent effects.

## Parameter snapshot boundary

The current adapter takes a base snapshot and returns a separate modified
snapshot. It does not mutate the caller's base values. Every continuous lane
may be routed to any supported destination; lanes assigned to the same Patch
field are summed before clamping. Pitch modulation likewise includes every
lane routed to PITCH. If no pitch modulation and no quantisation are active,
the base note float is retained without quantisation.

The future C++ boundary must copy the *complete* `PerformanceState` and
`Patch` into audio-owned storage before calling `Part::Process`. UI/main-loop
writers must not modify those objects while the audio renderer reads them.
Use a coherent mailbox or a block-boundary snapshot; do not rely on a volatile
pointer swap without a memory-ordering protocol.

## Explicitly not approved/performed in this step

- No calls to `ric_dsp_construct`, `ric_dsp_init`, Strummer, or Rings from the
  audio ISR.
- No live audio routing, target firmware build, Harbor package, merge, or release.
- No CPU-cycle or RAM/POOL budget claim.
