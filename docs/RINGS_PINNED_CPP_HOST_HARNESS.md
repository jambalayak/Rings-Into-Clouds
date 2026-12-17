# Pinned Rings C++ host harness and staged API

The workflow compiles the actual upstream Rings source at
`08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4` and its nested stmlib revision
`e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`. Project-owned overlays are
applied to a temporary CI checkout. The pinned submodule sources and gitlinks
are not modified.

## Sample-positioned Part API

`rings::Part::ProcessWithStrumEvents()` is additive; the original
`Part::Process()` remains the no-event reference path.

- An empty event list delegates to the original renderer.
- Events retain their sample offsets and T1/T2 source masks.
- Modal uses the shared voice timeline to apply pitch/voice ownership and
  excitation changes at the requested sample positions. One event is tested
  at polyphony 1, 2 and 4; the two-event path is restricted to one voice.
- FM Voice and the three Plucker-backed models use sample-positioned trigger
  cursors at one voice. Unsupported model/polyphony/event combinations are
  rejected before DSP state is changed.
- Plucker event rendering is compared sample-for-sample with the original
  renderer split at the event boundary, including offsets at the first,
  middle and final sample of a block.

The C boundary now exposes the same capability through
`ric_rings_process_events()`. It accepts at most two ordered events within a
single Rings chunk of no more than 24 samples. The existing
`ric_rings_process()` remains the no-event compatibility entry point and
delegates to the event-aware function with an empty event list. Invalid event
count, source masks, reserved bits, ordering and offsets are rejected before
calling the DSP or writing the output buffers.

## Test coverage

The pinned host workflow checks:

- all five product models at polyphony 1, 2 and 4 for finite output,
  no-event equivalence and offset-zero T1/T2 compatibility;
- Modal sample-positioned pitch, excitation and voice-allocation timing,
  including polyphonic cases and two events at distinct offsets;
- complete Part-level delayed-event dispatch for Sympathetic String, String,
  FM Voice and Quantized Sympathetic String at one voice;
- FMVoice and Plucker cursor validation, including exact event timing;
- Plucker equivalence against the original split-span renderer;
- C ABI event forwarding for all five models, with no output change before
  the requested event and a post-event response;
- invalid C ABI events leave output buffers untouched;
- sample-rate conversion, absolute-frame event scheduling, onset/Strummer
  planning, and continuous multi-block frame-count continuity.

Each comparison uses deterministic stmlib random seeds where applicable so
the Plucker's shared random stream does not create false differences.

## Integration boundary and remaining work

The C ABI event bridge is now available to the firmware, but it is **not yet
called by the live FM-1 audio path**. The standard firmware build still does
not compile and link the Rings C++ DSP objects as an active instrument.
The target C++ compile/link and memory workflows remain diagnostics; a
successful link does not establish audible runtime integration or deadline
safety.

A standalone `rings_stream_bridge.h` now composes those pieces behind an
injectable operations table, with direct bindings to the Rings C ABI. It owns
persistent up/down converter state, maps block-relative T1/T2 offsets to the
absolute Rings timeline, coalesces simultaneous triggers, runs the Strummer
once per converted block, and calls Part in event-bounded chunks of at most
24 frames. OUT and AUX are downsampled independently. Its host test covers
long runs of 32-frame blocks, exact round-trip frame counts, one-shot Strummer
consumption, event coalescing, channel independence, and preflight rejection.
The mock-operations bridge test passed in run 49179976942, including 102
consecutive 32-sample input blocks with exactly 32 output frames each,
complementary converter-phase invariants, simultaneous T1/T2 coalescing, and a
second trigger carried across a block boundary. An additional end-to-end test
then bound the bridge directly to the real C ABI and pinned Rings DSP: all five
models rendered eight continuous blocks with exact 32-frame returns, and a
sample-positioned T1 event produced a response only after its mapped position.
Both tests passed in the complete host job, run 49180529472.

After that host test passes, the next integration stage can connect one Rings
instance to the part render and mix path. It must preserve the existing
MIDI/track behavior and the optional four-mode Clouds processor. Target memory
headroom, target instruction cost, audio deadline behavior, and Harbour audio
behaviour must be measured before calling the instrument complete.

No second Rings instance, firmware release, merge, flash, or hardware test is
authorised by this host API work.
