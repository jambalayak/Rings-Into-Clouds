# Pinned Rings C++ host harness and staged API

The workflow compiles the actual upstream Rings source at
`08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4` and its nested stmlib revision
`e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`. It applies a project-owned patch
from `patches/eurorack/0001-part-process-with-strum-events.patch` only in the
host test checkout. The upstream submodule itself is not modified.

## Implemented API stage

`rings::Part::ProcessWithStrumEvents()` is additive and leaves the legacy
`Part::Process()` implementation untouched. This first safe stage accepts:

- zero events: delegates directly to legacy `Process()`;
- one event at sample offset zero: sets the legacy strum boolean and delegates
  to `Process()`, preserving its note-filter cadence, voice rotation and
  model-specific excitation behaviour;
- source masks T1, T2 or coincident T1|T2.

It rejects non-zero offsets, more than one event, null event arrays with a
non-zero count, empty source masks and unknown source bits **before touching
DSP state**. It does not pretend that sub-block calls provide accurate
intra-block timing. The continuous block renderer needed for non-zero offsets
is not implemented yet.

## Tests

The C++ harness runs all five approved Rings models at polyphony 1, 2 and 4.
It checks:

- finite output from the legacy path;
- sample-exact no-event equivalence between the new and legacy entry points;
- sample-exact offset-zero equivalence for T1 and coincident T1|T2;
- rejection of unsupported event requests;
- bypass copy behaviour.

Each pair of independently initialised Parts receives the same stmlib RNG
seed before its corresponding block, so the Plucker's shared random stream
does not make the comparison spuriously differ.

## Limits

- The new API does not yet support non-zero sample offsets or two distinct
  events in a block.
- No model DSP implementation was rewritten; legacy DSP remains the
  authoritative renderer.
- The patch is applied by this isolated host workflow only. It is not wired
  into the firmware build.
- No Marbles/audio-path connection, target firmware build, Harbor package,
  merge, release, or target CPU/RAM claim was made.
