# Controlled Harbor performance isolation (diagnostic only)

The 128-frame build 538 and 256-frame build 539 both fail sustained Harbor
real-time playback on the Pixel 10 Pro. At 240 MHz the overloaded intervals
were typically 0.61–0.75x and 0.65–0.70x respectively. Dropped-frame counters
have different histories; do not compare the totals. The 256-frame screenshot
showed 6562 us peak half timing versus its 5802.67 us deadline. No reduction of
Rings models, modes, polyphony, decay, FIR quality or synthesis precision is
justified by these observations.

## Build-time controls
All comparisons use the 128-frame exclusive polled dry Rings diagnostic. The
boot-only DAC path (FELUCCA_RIC_PERF_DAC_ONLY=1) bypasses mix_block and
measures silence or the existing quiet PLAY reference tone. Holding PLAY on
the full dry variant replaces output *after* mixing; it is not a DSP bypass.
FELUCCA_RIC_PERF_EXCITE=1 runs a one-shot, sample-positioned 0/1/2/4-lane
note schedule (four note-ons at 5/10/15/15 rendered seconds approximately,
four note-offs at 20 rendered seconds) through the original owner stream.
Times are rendered-sample times, not phone wall time. Block windows use actual
post-render ownership and active released-tail counts:
0..4 = owned only; REL = no ownership, at least one undrained tail;
MIX = both. Each class captures at most 1024 valid 32-frame blocks.
A boundary block can contain a transition. An empty class is no evidence.
Stage sums must fit within measured consumer time, otherwise the whole sample
is rejected. Reject counts are reported on the second lane screen.

* GLO, turn ALGO: gap view, legacy profiling/histogram, lane table A, lane table B.
  GLO recaptures snapshot. Table A: N, total DSP, PART, DOWN, TAIL.
  Table B: N, UP, STRUM, total block, REJ. All means are guest microseconds.
* PROFILE_OFF=1 sets the stage profiler off at boot; REC does not alter
  profiling during the deterministic excitation variant. Compare same patch,
  clock, fresh boot and excitation timeline. Stage times in OFF must be zero.
  Total block timing remains instrumented; this is not a globally uninstrumented
  firmware (the disabled stage-hook calls/checks still exist).
* LCD_OFF=1 skips ordinary runtime UI drawing; SCAN_OFF=1 skips GPIO input
  scanning while preserving timer and deferred I/O service. Run each with
  EXCITE=1 separately; compare to EXCITE alone, not to different DMA sizes.
  They intentionally impair the UI; Harbor health is the external measurement
  for those variants. Do not flash physical hardware. These flags are not
  production defaults. Capture normal DAC-only and excitation screenshots first;
  only use the headless variants if the initial A/B remains ambiguous.
* Fix Harbor clock and JIT if offered, keep foreground/route constant, start a
  fresh boot and avoid instrument controls during the one-shot experiment.
  Compare speed, load, late/muted intervals and per-interval dropped frames,
  not arbitrary historical totals. Repeat for reproducibility. Stage timer
  instrumentation and guest timer advancement are not direct host/JIT cycles.

## PI32v2 evidence before this change
Target link #736 at 92b0804a67061f89246382cfa0d9f0c958447df4:
normal dry image 437656 B, RAM free 7712 B, POOL 11664 B;
excitation 437732 B, RAM free 7696 B, POOL free 11664 B;
DAC-only 370640 B, RAM free 18064 B, POOL 14752 B.
Linked stage begin/end 30/40 B, Part::ProcessWithVoiceCommands 6476 B,
OwnerStreamProcess 5518 B, String::ProcessInternal variants 3160/2330 B,
VoiceTailDrained 986 B, VoiceTailEnergy 788 B. These are static sizes,
not instruction counts or execution costs. Linked FIR tables are float only,
6528/24192 B; exact host stream hash 75ac8764 over 441177 frames (reference
0.117185 s, optimized 0.037954 s on CI host, not PI32v2).
Both DMA host simulations reproduced hash e27a5dc5 and zero late events.

New target checks separately link LCD-off, scan-off, profile-off excitation
variants with runtime 4/8 KiB reserve gates, no package produced. No DSP
algorithm changes in this phase. Audible quality, actual Harbor speed and
physical runtime memory high-water are not established by static target links.
