# Compact stereo reverb candidate

Status: isolated DSP prototype and host-tested candidate. It is **not** connected to the live audio graph and is not yet accepted for firmware use.

## Implementation

`rings_stereo_reverb.c` implements a four-line fixed-point feedback-delay network. Four relatively-prime delay lengths (701, 809, 907 and 997 samples) are mixed by a normalized orthogonal Hadamard feedback matrix. Stereo input is injected independently into left/right line pairs. A per-line one-pole damping state controls high-frequency decay.

- Delay storage: 3,414 signed 16-bit samples = **6,828 bytes**.
- Additional state: four 32-bit damping accumulators, four cursors, per-line loud-sample counts, a coherent parameter mailbox, clear request and tail-status flag.
- No heap allocation, floating-point math, locks, 64-bit multiply, or sample-rate converter.
- Processing uses native signed Q15 interleaved stereo samples.
- Feedback is bounded to 32,112 / 32,768 (about 0.98); damping and wet mix are Q15 controls.
- Bypass outputs the dry input while continuing to process the network, so existing tails are not discarded. `clear()` queues an explicit tail clear for the next audio block.
- Parameter changes use a sequence-counter mailbox and are applied as one coherent snapshot at block start.
- Tail activity is tracked with per-line above-threshold sample counts and published as an atomic flag; querying it is constant-time and safe from the main loop. Processing permits exact in-place buffers but rejects partial input/output overlap before changing state.

The current feedback parameter is a raw bounded coefficient, not a calibrated decay-time-in-seconds control. Delay geometry is fixed in this prototype: a user-facing SIZE control and its smooth transition behaviour are not implemented yet. UI parameter mapping and perceptual tuning remain open. The delay lengths are a prototype choice and must be auditioned and profiled on target.

## Verification and measured target footprint

The focused host test checks exact bypass/dry output, tail preservation through bypass, queued block-boundary clear, invalid parameter rejection, partial-overlap rejection, storage size and bounded output at maximum feedback. The ABI harness also checks the queued clear and reports the reverb state through `ric_dsp_get_sizes()`; host assertions keep the complete state at or below 7,000 bytes.

The PI32v2 two-slot target link diagnostic with the reverb state and callable ABI included measured:
- Image: 413,280 bytes.
- Ordinary RAM: 61,812 / 73,728 bytes used; 11,916 bytes free.
- POOL: 189,992 / 368,640 bytes used; 178,648 bytes free.

This is a target link/memory result, not a CPU timing measurement, package build, or live audio test.

Still required before audio integration:
1. Listen/audition and tune decay/damping across the intended musical range.
2. Measure worst-case CPU at FM-1 native sample rate on target.
3. Re-check static placement and preserve required RAM/POOL headroom after the final audio graph and both Rings parts are integrated (the current isolated-node placement is measured above).
4. Integrate as a distinct optional graph node after Clouds (or other explicit patch routing), not as a hidden global send.
5. Verify patch persistence, stereo image, rapid parameter changes and audio-deadline behaviour.
6. Keep the node bypassable without truncating tails.

This prototype does not reinstate the retired Felucca global ROOM / SPRING / HALL buses.
