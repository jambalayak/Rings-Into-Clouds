# Controlled excitation: FPU and DMA publication audit

## Evidence from the two 100 MHz desktop runs

Both comparison packages emitted the PLAY reference beep but no audible Rings
excitation. Baseline HOME was refreshed after 280.9 s: BLOCK 321784, PUB 75052,
HALF 80717, LATE 5441, EVT 8, BAD 0, ACT 1, DAC 339, OVR 0, PART 713 us,
DSP 1141 us, Hus 6196 us. RAW/CFG are sampled, not proof of continuous delivery.
Hardware-FPU HOME was a much older-looking snapshot (BLOCK/ENTRY 4, PUB 0);
GLO subsequently showed PRIME 4259 and SCANlate 19790, inconsistent with an
ongoing four-block-only run. HOME/GLO redraw only on explicit input, so do not
infer a stall from the initial snapshot. Both GLO screenshots showed BOOT 1,
RST/FAULT 0. Host speed snapshots differ in duration and activity.

The 128-frame DMA half period is 2901.33 us (544 TIMER4 ticks/frame, 24 MHz).
Four CTL=32 blocks must be rendered per half; the recorded active DSP maximum
alone is 1141 us/block, not an average. Hus 6196 us exceeds two half periods.
A render may advance the deterministic 5/10/15/20-second excitation timeline
and produce nonzero PCM, yet be discarded at the window/age guard. Existing
DAC peak is measured before copying into DMA. Existing PUB includes silent
halves. Neither proves audible Rings. Master, FX bypass and original DSP
must remain unchanged while this path is isolated.

## FPU and scheduling audit

MODFM1 reports an exact single-precision runtime probe on physical FM-1, not
evidence that our app or either emulator executes the same instructions
correctly. The baseline C++ Rings code already uses -mcpu=r3 -mfprev1;
the comparison switches only application C flags. The local fm1_isr.S
wrapper saves PSR/RETS/RETI and r0-r3 around C calls; no explicit separate
FPU context save is shown. Audio ALNK0 and TIMER5 IRQ sources are masked in
this polled diagnostic; Rings renders on the sole main-context owner, not
CPU2. No evidence justifies adding speculative register save instructions.
Other exceptions, target ABI assumptions and emulator FPU behavior remain
unverified. A boot arithmetic smoke test exercises multiply/add/divide and
float-to-int with exact operands under the actual C flags; it is not a
context-switch test or equivalent-PCM test.

## Instrumentation

- On GLO rotate ALGO until C FLOAT: PASS/FAIL appears (fifth view). Press
  GLO again to capture a fresh snapshot. ENTRY/PUB are current global counts.
- SYNTH = rendered nonzero Rings halves; AUD PUB = those reaching a
  complete guarded DMA write and final ACK; AUD LOST = those discarded;
  PENDING = one staged nonzero half awaiting classification.
- SYNTH = AUD PUB + AUD LOST + PENDING (until integer wrap).
- GEN PEAK is the generated Rings magnitude; PUB PEAK is the maximum
  acknowledged Rings magnitude. Same Q15 units. The PLAY reference never
  counts toward these signal metrics. In a mixed probe/Rings half, only
  non-probe samples contribute to the Rings peak.
- No DSP state, note timing, gain, resampling, DMA size, or ownership gate
  changes. No additional scan of DMA memory. Successful ACK means software
  publication, not proof of physical output; aborted writes can be partial.
- Existing one-shot timeline still ends after release. Fresh boot each run;
  listen from boot, not only after 60 s. Use the same fixed clock, volume,
  JIT and foreground state. Capture fresh HOME and the GLO fifth view after
  the run; collect per-lane GLO views and the emulator's health report.
- If SYNTH > 0 and AUD PUB = 0 (or AUD LOST dominates), prioritize missed
  deadlines and renderer throughput. If PUB PEAK > 0 but output remains
  silent, investigate DMA format/codec/emulator consumption and active
  phase publication. If SYNTH = 0, inspect event/consumer and float results.
