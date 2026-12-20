# Optional modular reverb plan

## Product decision

The inherited Felucca global ROOM / SPRING / HALL buses stay removed. RINGS INTO CLOUDS may add a new reverb later, but only as an optional, patchable audio-processor node. It must not silently return as a permanent global send or take memory reserved for the two Rings instances and Clouds.

## Intended behaviour

- One independently enabled reverb node in the first implementation.
- Stereo input and stereo output, with explicit dry / wet mix.
- Patchable after Clouds, after Rings, or on a parallel branch through the modular graph.
- Parameters belong to the node: DECAY, DAMPING, SIZE and MIX. Add PRE-DELAY only if its storage cost is justified.
- Bypass must preserve the tail; clearing a tail is a deliberate user action or a documented patch-load policy.
- Save and restore all parameters and routing as part of the patch.
- MIDI clock is not required for the core reverb algorithm. If a tempo-synchronised pre-delay is later added, it follows the shared MIDI clock without generating or echoing clock.

## Memory-first implementation candidate

Start by evaluating a compact four-line feedback-delay-network (FDN) or equivalent small stereo algorithm, using fixed, statically allocated buffers and the FM-1 native sample rate. Avoid a large sample-rate-conversion layer, long stereo delay buffers, dynamic allocation and a second independent global bus.

A provisional design target is no more than 12 KiB of delay/diffuser storage for one instance. This is a design ceiling to evaluate, not a measured fit claim. The final buffer lengths, numeric format and CPU cost must be established against the actual target compiler and measured Rings + Clouds build. If a convincing reverb cannot meet the budget, present the measured options rather than reducing Rings/Clouds fidelity without approval.

## Integration and acceptance gates

1. Define typed stereo audio ports and graph-node lifecycle (initialise, process, bypass, tail-active, clear).
2. Allocate all state statically, outside the audio interrupt; no heap allocation, locks or flash access in the render path.
3. Measure exact target sizeof, linker placement and worst-case CPU for one instance.
4. Prove stable decay and bounded output at minimum / maximum DECAY, DAMPING and MIX, including silence and rapid parameter changes.
5. Verify dry signal, stereo image, tail continuity through bypass, patch save/load and graph routing.
6. Re-run MIDI clock jitter and audio-deadline tests with the node enabled.
7. Only enable it in a release when the measured memory map retains the project's required RAM and POOL headroom.

## Current implementation status

A first fixed-point stereo FDN core now exists in
`firmware/src/rings_master_reverb.h`. It uses four prime-length int16 delay
lines (8,728 bytes of delay storage), a normalized four-way Hadamard feedback
matrix, damping, decay, size and wet-mix controls. Its state is caller-owned
and statically allocatable; it performs no allocation or locking. Bypass stops
new excitation while allowing the stored wet tail to continue.

A host regression test in `tests/rings_master_reverb_test.c` passes as
part of the pinned host workflow (run 50695496520). The core is now connected
to the master stereo output in `firmware/src/fx.c`, after master protection
and before the metronome click. `firmware/src/main.c` initialises and clears
its fixed `.pool` allocation before starting the audio ISR. The current
product defaults are 25% wet, 0.90 feedback/decay coefficient, moderate
damping and full delay size.

The FM-1 target memory link now confirms the reverb occupies 8,768 bytes
in `.pool`; free POOL is 23,408 bytes and free RAM remains 14,260 bytes
(workflow run 50695715692). The diagnostic image is 614,016 bytes and exceeds
the app XIP slot by 32,452 bytes, as expected for the additive Rings/Clouds
memory audit rather than a release build.

This is the first audible-path integration, not final acceptance: no user
control or patch persistence is wired yet. The report-only pi32v2 target hot-loop audit now reports a static cost
estimate of **280** for `master_reverb_block` (no baseline was added or
changed). The same diagnostic profile reports `fm1_alnk0_irq` at 10,063
against its existing 4,196 budget (+140%). This is a static instruction-loop
heuristic, **not CPU cycles**; the diagnostic still includes the broad legacy
firmware and does not isolate the reverb's contribution to the ISR total.
Decay quality, tail/bypass behaviour in the actual mixer, and audio-deadline
safety still need verification. The reverb core supports tail-preserving
bypass, but the current master route leaves it enabled. Do not describe the
reverb as release-ready until those gates pass.
