# Rings DSP polyphony integration contract

Status date: 2026-12-22

Pinned DSP baseline: `pichenettes/eurorack` commit
`08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`.

This document is the cross-workstream contract for Chat 1 (DSP), Chat 2
(Marbles/producer), and Chat 3 (audio consumer). It distinguishes existing,
tested helper APIs from the not-yet-implemented Part-level DSP interface.
Nothing in this document authorizes connecting incomplete DSP to live audio.

## Supported product surface

Exactly five models are retained, in stable project order:

| Value | Model |
|---:|---|
| 0 | Modal |
| 1 | Sympathetic String |
| 2 | Inharmonic String (upstream `RESONATOR_MODEL_STRING`) |
| 3 | FM Voice |
| 4 | Quantized Sympathetic Strings |

The model enum terminator is 5. Rings FM Voice is the Rings model and is not
FM6. Maximum DSP polyphony is four persistent lanes; supported configurations
are 1, 2, 3, and 4. Each lane has its own owner, pitch, trigger/excitation,
release and tail state. A released lane remains unavailable for reuse until
its DSP tail detector confirms drain.

Upstream-compatible details that must be retained:
- Modal and FM Voice use one resonator/FMVoice object per lane.
- String-family models use the upstream string-slot mapping for the selected
  polyphony; sympathetic feedback must be isolated within each owner lane.
- All configured lanes advance once per original audio block, including
  released/tailing lanes.
- Preserve the upstream three-lane ping pattern and odd/even OUT/AUX routing
  on the legacy/no-event path.
- Reverb and limiter remain block-scoped; they are not called once per voice.

## Existing helper API surface

These helpers exist in project-owned headers and are not, by themselves, a
complete Part renderer:

1. `ric::rings_event::ProcessBlock()`,
   `BuildVoiceSpans()`, `BuildVoiceTimeline()`, and
   `BuildVoiceFrequencyEvents()` in
   `firmware/src/rings_voice_event_scheduler.h`.
   They validate a strictly increasing, sample-positioned transition timeline,
   build half-open voice ownership spans, and normalize same-sample pitch
   writes. Their current timeline describes the legacy strum/voice-rotation
   model; it is not a general NOTE_ON/OFF owner allocator.

2. `ric::rings_event::GroupAllocatorApplyGroup()` and related operations in
   `firmware/src/rings_note_group_allocator.h`.
   The allocator supports one logical owner per chord group, source-scoped
   owner identity, exact owner/pitch matching for OFF and RETRIGGER, and
   independent logical ownership versus `tail_active`. It supports 1–4 lanes.
   A NOTE_OFF clears logical ownership but deliberately leaves the lane's tail
   active. Reuse is allowed only after `GroupAllocatorMarkTailDrained()`.

3. `ric::rings_event::BuildLaneCommandSchedule()` in
   `firmware/src/rings_lane_command_dispatch.h`.
   It routes NOTE_ON/OFF/RETRIGGER to the allocated lane and preserves a
   stable merged sample-offset order. STRUM remains a global action. This
   schedule does not render DSP.

4. `rings::Part::ProcessWithStrumEvents()` in the current generated
   upstream overlay. This remains a narrow strum/trigger compatibility API,
   not the owner-aware note API. It accepts zero events as the legacy
   `Process()` path, and validates at most two strictly increasing events
   with in-block offsets and T1/T2 source masks. Its model support is limited:
   Modal accepts one event at any legal offset for polyphony 1–4, and two
   events only at polyphony 1; FM Voice, Inharmonic String, Sympathetic String
   and Quantized Sympathetic Strings accept events only at polyphony 1.
   The FM Voice event path schedules internal-envelope triggers; the String
   path schedules Plucker triggers when the internal exciter is enabled.
   These String events do not retune the persistent String delay-line state.
   This API therefore does not establish owner-addressed NOTE_ON/OFF,
   independent pitch ownership, release, or multi-voice String polyphony.
   Invalid counts, pointers, offsets, ordering, masks and unsupported model /
   polyphony combinations are rejected before the DSP call. Do not infer
   general lane-command rendering from this entry point.

## Required Part-level DSP boundary (not implemented yet)

The final DSP integration must consume a fully validated, immutable lane
command schedule once per original Part block. Its semantic inputs are:

- selected retained model and polyphony 1–4;
- the original block's input/output buffers and sample count;
- the complete ordered command schedule produced after owner allocation;
- block-rate patch/performance controls.

The Part-level implementation must validate the entire schedule before
changing any model state or output. A rejected schedule leaves all DSP state,
outputs and command cursors unchanged.

For every lane, maintain independent:
- owner/source identity and held/released state;
- current pitch and any explicitly defined glide state;
- excitation/trigger state and lane-local input/noise scratch;
- lane-local sympathetic feedback scratch for the sympathetic models;
- event cursor, release/tail occupancy and quiet-block tracking;
- lane output and peak measurement.

At each event offset, render the preceding half-open sample span exactly once,
apply all same-offset commands in stable order, then continue. Offset zero is
applied before sample zero; valid offsets are `0..block_samples-1`.
Every lane renders exactly `block_samples` samples per Part call, even if it
has no event. Never implement sample accuracy by recursively calling the
whole Part or by restarting model Process() with segment-sized interpolation.

The public method name and concrete C++ parameter types for this Part-level
command entry point are intentionally **not frozen** in this revision. Do not
invent or integrate a speculative method signature. Chat 1 will publish that
signature only after a compiled implementation and tests establish it.

## Model-specific implementation requirements

- **Modal:** per-lane resonator frequency events and pulse insertion at the
  exact event sample; retain the original full-block position interpolation.
- **Sympathetic String:** per-lane string slots, Plucker/excitation state and
  sympathetic feedback. No feedback may cross owner lanes.
- **Inharmonic String:** per-lane Plucker and String state; preserve the
  original full-block delay/position/dispersion/damping trajectories and LFO
  cadence. Do not split String::Process into event-sized calls.
- **FM Voice:** per-lane FMVoice phase, envelope, feedback and trigger state;
  retarget pitch events in the uninterrupted full-block sample loop.
- **Quantized Sympathetic Strings:** same lane isolation as Sympathetic String,
  with quantization and string-slot mapping retained independently per lane.

All models must preserve natural tails after ownership release. Do not clear,
reinitialize, or steal a tailing lane to satisfy a new chord.

## Required proof before calling polyphony complete

Tests must demonstrate, for every retained model and relevant polyphony 1–4:
- simultaneous chords with distinct pitches and owner identities;
- overlapping strums and event offsets 0, 1, adjacent offsets and final legal
  sample;
- independent note release while another owner continues sounding;
- natural tail continuation after release;
- no lane reuse until its measured tail drains;
- exact lane output/peak attribution and no cross-lane sympathetic feedback;
- invalid/over-capacity transactions rejected atomically, leaving output and
  DSP state unchanged;
- no-event equivalence to the pinned legacy path and stable block-time
  interpolation across event boundaries.

A test that only proves two lanes produce nonzero output is insufficient.
Host tests are necessary but not sufficient: record target RAM, stack and CPU
cost before any live audio connection.

## Cross-workstream handoff

- **Chat 2 / producer:** deliver one complete NOTE_ON/OFF/RETRIGGER chord
  group per logical owner, preserving sample offsets and stable order. A chord
  must not be split into several NOTE_ON groups sharing one owner ID.
- **Chat 3 / audio consumer:** consume only the validated lane schedule and
  committed DSP output/peak contract. Do not call this Part renderer until
  Chat 1 publishes the implemented C++ signature and passing five-model
  evidence.
- **Chat 1 / DSP:** own the model overlays, per-voice scratch generator,
  model-specific tests, and final C++ API. Keep all incomplete work behind
  host tests; do not modify the live audio ISR or consumer.

## Current readiness

The existing scheduler, owner allocator, lane dispatcher, FMVoice/Plucker
event helpers, Modal timeline overlay and sympathetic-feedback isolation
tests are useful foundations. They do not yet prove independently controlled
four-voice operation across all five models. The Part-level lane command
renderer, complete per-model ownership/release path, and required five-model
independence matrix remain open. Production audio integration remains blocked.
