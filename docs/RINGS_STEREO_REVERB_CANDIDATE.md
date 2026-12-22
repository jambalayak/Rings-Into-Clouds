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

## Target timing source audit (2026-12-22)

The firmware already has a suitable monotonic hardware timing source for a
profiling-only harness. The existing FM-1 audio ISR in `firmware/src/audio.c`
uses `fm1_ticks()` at entry and completion, and converts elapsed ticks with
`FM1_TICKS_PER_US`. The source comments identify this as the 24 MHz TIMER4
timebase. The same ISR records maximum half-buffer render time in
`felucca_dbg.max_us`; its calculation subtracts the time spent in the higher
priority TIMER5 interrupt for the render-only figure, while the audio deadline
check includes the nested time.

This removes the need to invent timer-register access. It does not, by itself,
provide an isolated reverb measurement: the existing diagnostic measures the
whole audio half and there is no evidence yet that the reverb node is called
from that path.

### Profiling harness requirements

A future target-only benchmark should use the existing `fm1_ticks()` /
`FM1_TICKS_PER_US` pair and keep the benchmark out of the production audio
interrupt:

1. Initialise a statically allocated `ric_stereo_reverb_t` in a standalone
   diagnostic mode, not in normal boot or `mix_block()`.
2. Warm the processor, then time repeated calls to
   `ric_stereo_reverb_process()` with unsigned 32-bit tick subtraction.
3. Record the exact frame count, elapsed ticks, converted microseconds, and
   build/compiler configuration. Test both silence and sustained nonzero
   input with high feedback, since active delay/damping work is the relevant
   worst-case workload.
4. Measure queued clear separately. Its full delay-memory zeroing happens at
   the next process-block boundary and may be a much larger one-block spike.
5. Measure bypass separately: bypass still advances the network to preserve
   tails, so it is not a zero-cost mode.
6. Repeat enough blocks to report maximum and distribution, not only an
   average. Compare a block's worst-case duration with the real audio-block
   budget at the configured sample rate. Keep whole-ISR headroom separate from
   the isolated node's cost.

The existing audio ISR's `felucca_dbg.max_us` is useful as a later whole-path
regression metric once routing is integrated, but it cannot attribute cost to
the reverb while the processor remains disconnected.

No timer code, audio ISR, or production routing was changed as part of this
audit. The reverb's target CPU cost remains unmeasured until a standalone
PI32v2 diagnostic is actually built and run on hardware.

## Existing standalone diagnostic integration point (2026-12-22)

The repository already has a dedicated diagnostic boot path:

- `tools/build.py` recognises `FELUCCA_RINGS_BENCH_DIAG=1` and links an
  isolated Rings benchmark object set rather than the normal Rings/Clouds
  runtime link.
- `firmware/src/felucca.c` includes `tests/rings_benchmark_diag.c` only for
  this build.
- `firmware/src/main.c` checks the diagnostic flag before normal firmware
  initialisation, calls `lcd_init()`, enables IRQs, runs
  `rings_bench_diag_boot()`, and then stays in a watchdog-fed diagnostic
  loop. It does not call `audio_init()`, start USB, or enter the normal
  audio path.
- `tests/rings_benchmark_diag.c` runs the existing benchmark in bounded
  steps and reads `fm1_ticks()`. Its UI explicitly labels the current
  result as Harbor-emulator-only and warns that emulator ticks are not CPU
  cycles or FM-1 hardware performance.
- `tools/rings_delay_test/benchmark_runner.cc` currently measures the five
  Rings models at 1/2/4 polyphony. It does not instantiate or process the
  standalone C stereo reverb.

This is a suitable host location for a separate reverb-only diagnostic case,
but the existing benchmark is not itself a reverb benchmark. The target
diagnostic build currently obtains its DSP objects from
`tools/rings_delay_test/pi32v2_packed24_compile.py`; that object manifest
does not include `firmware/src/rings_stereo_reverb.c`. The diagnostic runner
and display also have no reverb result fields.

### Safe next implementation

A reverb benchmark should be added as a distinct diagnostic mode or appended
case, with its own static reverb state and stereo input/output buffers. The
diagnostic build must compile and link `rings_stereo_reverb.c` explicitly.
It should report raw TIMER4 ticks for repeated fixed-size calls, separately
measure ordinary processing, bypass processing, and the first block after a
queued clear, and display the sample count and timer frequency alongside
results. Keep this code behind `FELUCCA_RINGS_BENCH_DIAG`; do not include it
in normal boot or the audio ISR.

The diagnostic screen's current emulator-only warning must remain unless
there is an actual run on FM-1 hardware. A successful PI32v2 compile/link
proves target compatibility, not measured hardware timing. No reverb
benchmark has been run on the device yet.

## Standalone diagnostic benchmark implementation (2026-12-22)

A standalone reverb benchmark was first added behind the combined
`FELUCCA_RINGS_BENCH_DIAG=1` boot path. A follow-up audit found that this
also ran the five-model Rings benchmark first, so the diagnostic has now been
split into independent build modes:

- `FELUCCA_REVERB_BENCH_DIAG=1` selects the reverb-only diagnostic. It does
  not compile or link the upstream Rings benchmark object set and does not
  run the Rings benchmark at boot.
- `FELUCCA_RINGS_BENCH_DIAG=1` continues to select the existing Rings
  benchmark. The two diagnostic flags can also be enabled together when both
  screens are wanted.
- `tests/rings_stereo_reverb_benchmark.c` owns static reverb state and
  interleaved stereo buffers in `.pool`; it does not touch the production
  audio graph.
- `tests/rings_stereo_reverb_benchmark_diag.c` displays raw TIMER4 ticks for
  wet processing, bypass processing, and a queued clear. Each case measures
  128 blocks of 24 stereo frames; wet and bypass cases have eight warm-up
  blocks. The clear request is queued immediately before its measured block.
- `tools/build.py` compiles and links the reverb processor and runner only
  when `FELUCCA_REVERB_BENCH_DIAG=1` is selected.
- `firmware/src/main.c` enters the selected standalone diagnostic before
  normal firmware initialisation, without starting production audio or USB.
- `.github/workflows/rings-reverb-target-diagnostic.yml` performs a PI32v2
  compile/link and the normal target resource checks without packaging or
  installing firmware.
- The host audio test workflow includes a deterministic fake-timer test for
  all three benchmark cases.

The standalone PI32v2 diagnostic compile/link has passed in GitHub Actions
(run 50968696872). This proves target compatibility and resource placement,
not runtime timing or audio quality.

The benchmark now measures four workloads: sustained nonzero wet processing,
bypass while the network continues to run, the first block that applies a
queued clear, and zero-input silence. Each workload has eight warm-up blocks
except the clear case, whose timed first block deliberately includes the
queued delay-memory clear. It then measures 128 calls of 24 stereo frames.
Results include minimum, nearest-rank p95, maximum and integer mean TIMER4
ticks; the display shows maximum/p95/mean.

### FM-1 hardware measurement procedure

The diagnostic is deliberately separate from normal firmware audio and USB.
To obtain meaningful measurements:

1. Build the dedicated target with `FELUCCA_REVERB_BENCH_DIAG=1` using the
   PI32v2 toolchain. The checked-in target workflow performs compile/link and
   resource checks only; it does not package, flash or install firmware.
2. Run that diagnostic image on an actual FM-1 device, not Harbor emulator.
   The screen identifies the four workloads and reports TIMER4 ticks.
3. Record all four rows and the exact firmware commit, toolchain/build
   configuration and device revision. Repeat after a cold boot and after a
   second run; investigate materially different maxima.
4. TIMER4 is 24 MHz, so nominal microseconds are ticks / 24. A 24-frame block
   at 24 MHz / 544 is 544 microseconds, or 13,056 TIMER4 ticks. Compare the
   isolated maximum against that ceiling, but do not treat the whole 544 us
   as available production budget: the real audio path, interrupts and other
   effects also consume time.
5. The clear row is a deliberate one-block worst-case spike. Do not infer
   ordinary steady-state cost from it. Bypass is measured with network
   processing active to confirm tails are preserved rather than treating
   bypass as a zero-cost switch.
6. Save the observed values and compare them with the audio ISR's
   `felucca_dbg.max_us` only after the reverb is integrated. That ISR value
   measures the whole audio half and cannot attribute time to this node.

The emulator warning remains mandatory: emulator ticks are not FM-1 hardware
performance. No actual FM-1 device measurement has been made yet. The
diagnostic is a measurement instrument only; it does not connect reverb to
the production audio graph or authorize flashing/installing firmware.
