# Rings Sample-Event Overlay Architecture Audit

Date: 2026-12-18
Repository branch: `feature/rings-audio-consumer`
Pinned Rings: `pichenettes/eurorack@08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
Pinned FM-1 stmlib: `pichenettes/stmlib@d18def816c51d1da0c108236928b2bbd25c17481`

## Why this audit was needed

The generic event-bounded rendering design describes splitting each voice's DSP
render into multiple spans. The current repository implementation is more
specific: it uses model-specific sample cursors and, where possible, keeps the
existing full-block DSP loops intact. This distinction matters because the
existing block-sized parameter interpolators should not be restarted at event
boundaries.

## Actual build/test overlay path

The pinned upstream submodules are not edited in place. The host workflow
`.github/workflows/rings-part-host.yml` applies project-owned Python overlays
to the checked-out Rings source before compiling the host tests.

The target compile/link path in `tools/check_upstream_dsp_compile.py` creates
a generated source-patch tree under `build/upstream-dsp-compile/source-patches`,
copies the affected upstream source files there, and applies the same overlays
in the same order:
1. `tools/apply_rings_event_api.py`
2. `tools/apply_rings_modal_voice_timeline.py`
3. `tools/apply_rings_fm_event_cursor.py`
4. `tools/apply_rings_plucker_event_cursor.py`

It then compiles the patched C++ translation units for pi32v2. With
`--link-objects`, it recompiles the same patched source set without the
host-only `TEST` define and includes the Rings C ABI translation unit in the
object manifest. This is the target path; it is not merely a host-only mock.

`firmware/cxx/rings_clouds_abi.cc` calls
`Part::ProcessWithStrumEvents()`. Therefore the target overlay and the C ABI
must continue to be built from the same generated patched source set. Do not
assume that editing the stale patch file alone changes the target implementation.

## Stale patch file

`patches/eurorack/0001-part-process-with-strum-events.patch` is an early
offset-zero-only prototype. It rejects non-zero offsets and is not the overlay
sequence used by the current host workflow or target compile path. The current
implementation is in the four Python overlay scripts listed above. Keep this
difference explicit when reviewing tests or source changes.

## Model-specific event execution

### Modal

- The Part event API validates the complete ordered event list before entering
  DSP and routes it to `ProcessInternal()`.
- The Modal voice renderer still processes each voice over the full original
  block.
- The excitation filter is processed in contiguous spans when a delayed
  Modal event changes its cutoff: old coefficient before the event, new
  coefficient from the event sample onward. Its filter state persists.
- The Modal impulse is inserted at the exact sample index in the full-block
  input buffer.
- `Resonator::ProcessWithFrequencyEvents()` walks every sample once, applies
  frequency/coefficient updates at event offsets, and keeps one
  `ParameterInterpolator` for position over the original full block. It does
  not restart the position ramp at event boundaries.
- The Modal voice timeline overlay builds per-voice note/frequency events and
  routes the timeline's disjoint input spans to the corresponding voice.

This is sample-positioned event handling inside a full-block render, not
repeated calls to the whole Part and not repeated calls to Resonator::Process.

### FM Voice

`tools/apply_rings_fm_event_cursor.py` adds
`FMVoice::ProcessWithTriggerEvents()` by preserving the original FMVoice
sample loop and inserting envelope triggers immediately before the sample at
each event offset.

The four original `ParameterInterpolator` objects are still constructed once
for the complete supplied block. Carrier/modulator increment, brightness and
feedback trajectories therefore keep their original block denominator and
advance exactly once per sample. This implementation does not need persistent
cross-segment interpolation cursors.

### String / Plucker

The Part String renderer calls Plucker's event cursor to produce the complete
noise-burst buffer for the original block, then calls the original String
renderer once for the full block.

The Plucker event cursor renders the noise/comb process in spans:
- before an event, use the existing burst and comb parameters;
- apply `Trigger()` at the exact event offset;
- render the following span using the new trigger parameters.

The SVF state and comb delay-line state persist across those calls. The
Plucker helper has no `ParameterInterpolator` whose denominator depends on
span size. String's own delay/position/dispersion/damping interpolation,
frequency glide, LFO cadence, DC blocker, and String delay-line state remain
on the original one-call-per-block path. In particular:
- String's `ParameterInterpolator` objects are created once with full block
  size;
- `DampingFilter::Configure()` runs once with full block size;
- `String::set_frequency(..., glide)` is called once per string per block;
- each assigned LFO receives one `Next()` per block.

Thus the persistent String cursor design in
`RINGS_DSP_PERSISTENT_INTERPOLATION_DESIGN.md` is a guardrail for any future
refactor that splits String::Process itself; it is not a requirement for the
current Plucker-trigger overlay.

## Important scope limits

- The current Part event API deliberately supports only bounded cases. The
  host overlay validates at most two strictly increasing events per call.
- Non-zero-offset Modal events support the tested polyphony cases (1, 2, 4).
- Non-Modal FMVoice and String/Plucker event dispatch is currently restricted
  to one voice. This is not proof of general polyphonic event-group ownership.
- The Plucker helper supports multiple events internally, but Part's current
  API and its validation impose the smaller bounded event count/order contract.
- The host tests exercise the overlay-generated source. The target compile path
  compiles the same overlay-generated source for pi32v2, but compile/link
  success does not prove audible hardware timing or final CPU headroom.

## Review findings and tests to preserve

1. Keep FMVoice trigger insertion inside the original full-block sample loop;
   do not replace it with one Process call per event span unless the four
   interpolation trajectories are redesigned and differentially tested.
2. Keep String::Process as one full-block call while using the Plucker event
   buffer to position the noise trigger. Do not call String::Process once per
   Plucker span.
3. Keep Resonator position interpolation initialized with the full block size;
   apply frequency events inside its sample loop.
4. Keep Plucker comb/SVF/delay state continuous across event spans. Compare
   event-cursor output against a reference that calls legacy Process on the
   pre-event span, Trigger at the boundary, and legacy Process on the
   post-event span.
5. Preserve tests at offset zero, offset 17, and final legal sample; multiple
   ordered events; invalid offsets; no pre-event output changes; and no-event
   equivalence.
6. Preserve the target frame-size warning `-Wframe-larger-than=1024` in the
   compile path and measure target CPU/stack before widening event limits.

## Readiness

The current sample-trigger overlay architecture avoids most of the generic
per-voice segmentation hazards by keeping FMVoice, String, and Resonator on
single full-block sample loops. Plucker is the intentional span-based helper
and has dedicated split-reference equivalence tests.

The remaining work is not to add a generic interpolation cursor blindly. It
is to audit the exact generated overlay implementation against the tests,
expand only the supported event/voice cases required by the transaction
consumer, then measure target CPU and stack and connect it only after producer
call sites and ownership transactions are complete.


## CI provenance checked during this audit

The following checks completed successfully on producer-branch commit
`a93f60f975eba3156b5b0aac20aa71203bec3ff5` (branch
`feature/marbles-complete-generator`):

- Pinned Rings C++ host harness:
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50171606595
- RIC engine arena target compile-only:
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50171606513
- RIC two-slot target link diagnostic:
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50171606586
- RIC two-slot garbage-collection link comparison:
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50171606697
- RIC two-slot -Oz plus GC link comparison:
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50171606573
- Quick host tests:
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50171606574

The event API overlay, Modal timeline overlay, FMVoice cursor overlay,
Plucker cursor overlay, target compile script, and
`tests/rings_part_host_test.cc` have identical blob SHAs on that tested
producer commit and the current audio branch at the time of this audit.
However, `tests/rings_part_sample_event_test.cc` and the workflow YAML differ
between the branches. These successful runs are therefore evidence for the
shared overlay/target-compile implementation, not a claim that every test
currently listed on the audio branch has run against its exact HEAD.

The audit/documentation commits themselves are docs-only and did not trigger
the path-filtered Rings host workflow.
