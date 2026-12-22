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

The current DSP feature branch has added a published VoiceCommand field named
reset_before_note_on. It is set on a NOTE_ON command when the allocator has
deliberately stolen that command's lane. The DSP-side dispatcher validates that
the marker is boolean and is present only on NOTE_ON note-group commands. The
intended DSP adapter action is to call the lane-local Part::ResetVoice(int32_t
voice) immediately before applying that stolen NOTE_ON excitation. This reset
is restricted to the allocated lane and must not alter its selected damping.
Ordinary NOTE_OFF and natural tail handling must not reset the lane.

The Chat 3 branch's current VoiceCommand definition predates this field.
Therefore its present adapter/dispatcher/cursor cannot yet carry or validate the
steal-reset marker. This is a known branch compatibility delta, not a reason to
guess at the final Part renderer API or to cherry-pick DSP changes into this
branch. On the dedicated integration branch, reconcile the exact published
field and semantics end-to-end: transaction consumer -> dispatcher -> sample
cursor -> DSP adapter. Add regression coverage proving the marker survives
unchanged, invalid marker/action combinations fail closed, and reset is applied
only by the DSP-owned adapter immediately before the explicitly stolen NOTE_ON.

The DSP branch's latest owner-renderer contract still explicitly says the
production Part-level owner-aware renderer is not implemented. The reset marker
and passing lane-reset tests are preparatory lifecycle pieces; they do not make
live audio ready.
