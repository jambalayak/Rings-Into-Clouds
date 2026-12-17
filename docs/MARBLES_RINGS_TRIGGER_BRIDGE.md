# Marbles-to-Rings sample-offset trigger bridge

Branch: `feature/marbles-complete-generator`

## Decision

Use a bounded, sample-offset event plan as the hand-off contract. Do **not**
call `rings::Strummer::Process` once for each Marbles event, and do not split
the existing `Part::Process` call into ordinary smaller calls.

The new host-testable planner is
`firmware/src/marbles_rings_trigger_bridge.h`. It accepts T1/T2 events for one
audio block, validates offsets, sorts different offsets, and preserves source
identity. If T1 and T2 coincide, the planner retains both bits in one event
mask; it does not pretend that the current Rings API can render two independent
strums at that instant.

## Why the existing APIs are insufficient

Pinned upstream source: `pichenettes/eurorack` revision
`08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`.

- `Strummer::Process` is an audio-onset detector and inhibit gate. Its
  `inhibit_counter_` is decremented once per call, not once per audio sample.
  Calling it for each Marbles event would make the inhibit interval depend on
  the number of events/calls.
- `Part::Process` calls `NoteFilter::Process(note, strum)` once per invocation.
  The filter coefficients are initialised for the normal Rings block cadence.
  Repeated calls on sub-blocks would speed up its smoothing/median history.
- The current Part code makes internal excitation decisions at the beginning
  of a block: Modal inserts an impulse at `resonator_input_[0]`, String calls
  `Plucker::Trigger` before processing its block, and FM Voice triggers its
  internal envelope before processing its block.
- `PerformanceState::strum` is one boolean. It cannot encode two event times
  or distinguish T1 from T2.

Therefore the legacy block-boolean API is only equivalent for one event at
sample offset zero. The planner exposes this as
`MARBLES_RINGS_TRIGGER_BLOCK_BOOLEAN_COMPATIBLE`. Every other non-empty plan
sets `MARBLES_RINGS_TRIGGER_NEEDS_OFFSET_AWARE_PART`.

## Recommended future DSP API

When the separate live-DSP integration gate is approved, add a new explicit
entry point to the pinned Rings fork (keep the upstream-compatible
`Part::Process` unchanged for existing callers):

`Part::ProcessWithStrumEvents(state, patch, input, out, aux, size, events, count)`

The implementation should:

1. Validate a maximum of two events and require each offset to be less than
   the block size; preserve sorted offsets and T1/T2 source masks.
2. Advance the normal pitch-filter smoothing exactly once per normal audio
   block. Add a dedicated immediate note-trigger operation for event edges
   rather than calling the whole Part/Strummer once per event.
3. Render the block in event-delimited sample ranges while carrying each
   resonator, filter, oscillator, plucker and envelope state continuously.
4. Move Modal's internal impulse, String's plucker trigger, and FM Voice's
   envelope trigger to the event boundary. Do not emulate these with repeated
   calls to the current Strummer.
5. Define simultaneous T1/T2 semantics explicitly. The current Rings
   performance-state boolean cannot make them two independent excitations.
   The initial safe behaviour should be one physical strum at that sample
   with both source identities retained for diagnostics/routing, unless a
   tested dual-excitation design is added.
6. Keep the event list audio-owned for the duration of the block. Do not let
   UI/main-loop code mutate it while the audio renderer consumes it.

This is a design contract, not an implementation of the new C++ DSP API.
Segment rendering must be tested against an unsplit reference for identical
audio when there are no trigger events, and for exact trigger sample placement
for every supported Rings model.

## Test coverage

`tests/marbles_rings_trigger_bridge_test.c` covers:

- a single offset-zero event (the only legacy-compatible case);
- a non-zero event offset;
- two events sorted by sample offset with distinct T1/T2 identity;
- simultaneous T1/T2 identity retained in a combined source mask;
- invalid offsets, disabled routes, and empty blocks.

The planner is not connected to `seq.c`, `mix_block`, the C++ ABI, Strummer,
or the Rings audio path. No firmware build, Harbor package, merge, or release
was made.
