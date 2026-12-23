# Rings DSP-to-audio handoff checklist

Status: preparation only. This document records compatibility requirements for the
separate DSP and audio-consumer workstreams. It does not declare or prescribe a
renderer function name, signature, object layout, or final C/C++ ABI.

## Ownership boundary

- Chat 1 owns Rings voice allocation and the DSP renderer. It is authoritative for
  owner-to-lane assignment, NOTE_ON, RETRIGGER, NOTE_OFF, independent excitation,
  release state, measured tail lifetime, and explicit oldest-voice stealing.
- Chat 3 owns validated transaction consumption, sample-rate adaptation, block
  scheduling, stereo hand-off, mixer/effects integration, and audio/boot lifecycle.
- Chat 2 owns production of keyboard, MIDI, Marbles, sequencer, ARP, strum, and
  release events.
- No workstream may substitute a guessed API for the renderer contract. The
  integration branch must adopt the actual published interface after inspection.

## Consumer-to-renderer compatibility requirements

1. **Validated input only.** Validate the complete transaction and build the
   bounded command schedule before advancing converter or DSP state. Overflow,
   malformed batches, unsupported actions, and incomplete source coverage must
   fail closed.
2. **Atomic actions.** Every NOTE_ON/OFF/RETRIGGER chord batch is indivisible.
   All members sharing an action's sample offset must be applied before rendering
   that sample. Release-all and MIDI bulk-release batches must also remain
   indivisible. Never render between members of a batch.
3. **Exact timing.** Preserve the transaction's sample offset through the input
   sample-rate converter and into the Rings block timeline. Offset zero, adjacent
   offsets, coincident actions, and the final legal sample must retain deterministic
   ordering. An event at block_samples is out of range.
4. **Stable ownership.** Preserve source and owner identity, note pitch, velocity,
   and action kind. The consumer must not infer owners from current UI/control
   state or reconstruct a NOTE_OFF chord from current pitch controls.
5. **Renderer-owned lane lifecycle.** The renderer/allocator owns lane assignment,
   release, measured-tail observation, reuse eligibility, and the explicit
   oldest-voice steal policy when all four lanes are occupied. The audio consumer
   must not call a lane reset on NOTE_OFF, clear a released voice, retune a
   tailing lane, or independently recycle a lane.
6. **Reset semantics.** Chat 1's lane-local Part::ResetVoice(int32_t voice)
   primitive is an internal DSP lifecycle tool. Its existence does not authorize
   Chat 3 to invoke it directly. Reset may occur only at a renderer-controlled
   lifecycle boundary after the renderer has applied its documented reuse/steal
   decision. A normal NOTE_OFF must preserve the selected damping and natural
   release behaviour. When VoiceCommand.reset_before_note_on is true on a
   NOTE_ON, the DSP/audio adapter must call Part::ResetVoice(voice) for that
   command's allocated lane immediately before applying that note's excitation.
   This reset must not touch any other lane or change the selected damping value.
   No reset is performed for an ordinary NOTE_ON or NOTE_OFF.
7. **Continuous rendering.** All allocated and tailing voices advance continuously
   for the complete block. Internal sample segmentation is acceptable only if
   every voice advances each sample exactly once and block-level accumulation,
   limiter, and DSP post-processing remain at their defined single block boundary.
8. **Voice-local signal state.** Independent excitation, resonator state, filters,
   Plucker/noise state, and sympathetic-string feedback must remain scoped to the
   owning voice. A voice's native OUT/AUX must be attributable before summation;
   one voice must not excite or overwrite another voice's feedback state.
9. **Stealing is explicit.** When all four lanes are occupied, use the DSP
   workstream's published deterministic oldest-voice policy. The result must make
   the stolen owner/lane observable to tests or diagnostics; do not disguise a
   steal as a natural tail drain. This is the deliberate exception to preserving
   every tail indefinitely.
10. **Trigger identity.** The product trigger mask is T1/T3. T2 is Marbles
    master-clock-only and must never be translated into a Rings strum. Same-sample
    T1/T3 coalescing follows the transaction contract; distinct offsets remain
    distinct.
11. **Output hand-off.** Keep Rings OUT and AUX separate through the renderer's
    stereo hand-off. Preserve host part level, pan, mute, insert, master, optional
    Clouds (Granular, Stretch, Looping Delay, Spectral), and reverb routing.
12. **Real-time constraints.** The final interface must have bounded command and
    scratch storage, no heap allocation in the audio path, documented buffer
    ownership/lifetime, and measured target stack/RAM/CPU costs. Do not copy the
    full transaction into another large stack object.

## Required evidence before audio integration

The published DSP interface and tests must demonstrate, across Modal, Sympathetic
String, Inharmonic String, FM Voice, and Quantized Sympathetic Strings:

- independent overlapping owners and independent excitation;
- atomic multi-note groups at exact sample positions;
- NOTE_OFF and RETRIGGER isolation while another owner continues sounding;
- natural release and measured per-voice tail behaviour;
- no lane reuse before the documented quiet-tail condition;
- deterministic oldest-lane stealing when all four lanes are occupied, with
  explicit evidence of the stolen owner/lane;
- lane-local reset isolation and idempotence at the renderer-controlled lifecycle
  boundary;
- per-voice OUT/AUX attribution and no cross-lane sympathetic feedback;
- no-event and offset-zero equivalence, block-boundary continuity, and fail-closed
  behaviour for invalid/incomplete batches;
- target memory, stack, and CPU measurements within the FM-1 budgets.

The audio workstream must then add adapter-to-renderer integration tests proving
that its actual interface consumes the bounded schedule without losing batch
atomicity, sample offsets, owner identity, or output attribution. Host-only
allocator or state-probe tests are not proof of production rendering.

## Current Chat 3 boundary

The audio branch currently has a validated transaction adapter, atomic command
batch metadata, a bounded lane dispatcher, and a sample cursor with host tests.
These are preparation/adaptation components, not a production Rings renderer.
They do not call Part::ResetVoice, do not render the five Rings models, and do
not enable the live mixer or normal boot path.

Keep mix_part() on the existing legacy path and retain the current CPU2 Rings
exclusion and link-anchor-only boot until the DSP interface, producer source
coverage, and end-to-end integration tests have all passed.

## DSP branch compatibility delta (2026-12-22)

The DSP branch's VoiceCommand now includes reset_before_note_on. Chat 1 sets it
only when a NOTE_ON is assigned a lane deliberately stolen by its allocator.
The DSP dispatcher rejects values other than boolean 0/1 and rejects a true
marker on anything other than a NOTE_ON note-group command. The DSP-owned adapter
must call Part::ResetVoice(voice) immediately before applying that NOTE_ON's
excitation, touching only that allocated lane and preserving its damping.

Chat 3 has now added the same field to its VoiceCommand and validates its
placement in the lane dispatcher. The marker is retained in both the merged
schedule and sample-cursor batch output. Host regressions cover valid marker
pass-through and rejection of non-boolean values and marker use on NOTE_OFF,
RETRIGGER, or STRUM. This is compatibility plumbing only: Chat 3's current
allocator does not implement the DSP branch's oldest-lane steal metadata, so
its transaction consumer does not yet originate a true marker. The field must
be populated only after the coordinated integration adopts the authoritative
allocator result; do not synthesize a steal indication in the consumer.

The production Part-level owner-aware renderer and its final callable interface
remain unimplemented in Chat 1's published contract. Chat 3 does not call
Part::ResetVoice and has not enabled live audio. The reset marker and passing
lane-reset tests are preparatory lifecycle pieces, not proof of production
rendering or readiness for live audio.


## Concrete audio-side ABI review (2026-12-22)

The current exported Rings C ABI is still the strum-oriented interface:

- `ric_rings_process_events(..., const ric_rings_strum_event_t *events,
  uint32_t event_count)` accepts sample-positioned T1/T3 trigger masks.
- `ric_rings_strum_event_t` contains only `sample_offset`,
  `source_mask`, and a reserved byte. It has no note owner, note pitch,
  velocity, allocated lane, NOTE_ON/OFF/RETRIGGER kind, or reset marker.
- `ric_rings_stream_ops_t.process` has the same strum-event signature, and
  `ric_rings_stream_abi_process()` forwards directly to
  `ric_rings_process_events()`. This is the exact existing stream-to-DSP seam;
  it is not an owner-aware renderer callback.
- `ric_rings_stream_process()` continues to own the 24-frame Rings chunking,
  sample-rate conversion, T1/T3 scheduling, and independent OUT/AUX return
  conversion. Its existing stream object owns fixed scratch arrays. Those
  responsibilities can remain on the audio side when the eventual DSP
  interface is adopted, subject to the actual renderer's buffer contract.

The owner-aware host preparation path is separate from this exported ABI:
transaction -> `VoiceCommand` batches -> lane dispatcher -> exact-sample
batch cursor. No function in the current stream ops table consumes that cursor,
and no current C ABI entry point accepts its commands. Do not cast the command
schedule to the strum-event type, overload trigger masks with note actions, or
add a guessed renderer function pointer.

### Reconciliation sequence when Chat 1 publishes the Part API

1. Inspect the published declaration, implementation ownership, and exact
   buffer/sample-count contract on the DSP branch.
2. Define the narrow adapter against that actual API; preserve the existing
   stream rate conversion and chunk boundaries only if compatible with the
   renderer's continuous full-block advancement requirements.
3. Feed complete command batches at their exact sample offsets. Apply all
   members before rendering that sample; render each allocated/tailing voice
   continuously and exactly once per sample.
4. Keep OUT/AUX voice attribution and stereo return handling explicit. Do not
   collapse them into the strum trigger event representation.
5. Prove the adapter with the five-model owner-isolation, release, measured-tail,
   steal/reset, timing, and fail-closed tests before touching `mix_part()`,
   `audio.c`, CPU2 routing, or boot order.

This review is documentation only. It changes no exported ABI, generated DSP
source, mixer call path, boot sequence, or playback enablement.

## Published DSP interface update (2026-12-23)

The preceding 2026-12-22 review is superseded for interface availability:
Chat 1 has published the owner-addressed Part renderer and per-lane tail
queries, and Chat 3 has ported them to this branch. The additive C ABI now
exposes `ric_rings_process_voice_commands()`,
`ric_rings_voice_tail_energy()`, and
`ric_rings_voice_tail_drained()`; ABI version is `0x00010003`.

The owner renderer and DSP dependencies compile/link in the target diagnostic.
The stream bridge remains on its legacy strum-event ops table and has not yet
been adapted to consume owner commands. The transaction producer's sample
clock domain must be confirmed with Chat 2 before mapping its offsets through
the FM-to-Rings rate converter.

The bridge rejects `reset_before_note_on` until Chat 1's sample-exact reset
gate passes for all five models. The existing reset primitive's block-start
semantics are not acceptable for deliberate stealing. No mixer, CPU2, boot,
or live-audio path is enabled. The requirements above for timing, batch
atomicity, ownership, stereo output, and target budgets remain in force.

## Target resource diagnostic (2026-12-23)

The target link diagnostic now passes with the owner-command renderer and
reworked two-pass lane dispatcher. The dispatcher no longer creates a
multi-kilobyte local `LaneCommandSchedule` copy; the previous 5,476-byte
stack-frame warning is absent.

Reported diagnostic headroom:
- Two-slot link: RAM free 10,228 B; POOL free 9,968 B.
- Rings-only link: RAM free 6,532 B; POOL free 178,152 B.

The Rings-only RAM margin is above the 4 KiB minimum, and the two-slot POOL
margin is above the 8 KiB minimum. These are diagnostic link figures, not a
claim that the production audio route is enabled or that runtime CPU has been
measured.

## Host integration evidence (2026-12-23)

The pinned Rings Part host harness passed on Chat 3 after the owner ABI and
dispatcher changes. It covered the five-model owner renderer, exact-sample
String frequency events, lane-local reset isolation, per-voice tail state,
C11 ABI layout, owner-command NOTE_ON/NOTE_OFF, tail queries, fail-closed
deliberate-steal marker rejection, lane-dispatch atomicity, streaming bridge
regression, and independent OUT/AUX stereo hand-off tests.

The host pass does not close the stream-to-owner-command adapter gate: the
existing streaming bridge regression still exercises the legacy strum callback.
The owner-command C ABI is tested independently and is not yet wired into that
bridge.

## Producer-to-ABI adapter progress (2026-12-23)

The producer's transaction offsets are FM-1 input-block frame offsets:
`events_block(n)` initialises `block_samples` with `n`, while Marbles
publishes the same `sample_offset` in its event record and derives the FM-1
timestamp using 544 cycles per frame. The rate adapter defines FM-1 as
24,000,000 / 544 Hz. Chat 3 will therefore map each offset through the
input-to-Rings converter exactly once.

Chat 3 added `rings_event_abi_adapter.h`, which performs a two-pass,
all-or-nothing transaction conversion using the shared note-group allocator.
It emits the public 16-byte owner-command records with complete batch metadata
for note groups, RELEASE_ALL, and MIDI bulk releases. Its only persistent
scratch is a caller-owned 64-command ABI array; no multi-kilobyte schedule is
created on the audio stack. Global STRUM and non-sample-exact reset markers
remain rejected.

The Marbles routing/trigger bridge now uses T1 and T3 for Rings triggers;
T2 remains master clock. The corrected routing, parameter adapter, trigger
bridge, and streaming scheduler tests all passed in Chat 3 host validation:
pinned Rings host run #51219750464 and Quick host run #51219688379. The
transaction-to-owner-ABI adapter tests also passed in the pinned run.

Producer integration is still incomplete: current production call-site audit
finds keyboard/MIDI group staging and raw Marbles STRUM staging, but no
standard-sequencer owner-transition, ARP owner-producer, or transaction
consumer call site in `seq.c`. Chat 2 must connect those producers and expand
T1/T3 into lane-addressed one-shot NOTE_ON/OFF commands before Chat 3 can
enable the owner-command stream adapter.
