# Rings Event Renderer: Target Stack and Bounded-Work Audit

Date: 2026-12-18
Branch: `feature/rings-audio-consumer`
Audited overlay source: current branch at `087382b0d5787c297a9c6b45bbd4feefc3e546ba`

## Scope

This is a static source audit of the project-owned Rings event overlays and
their target compile path. It does not claim a measured target stack high-water
mark, instruction-cycle count, or audio deadline margin.

## Bounded event work

The public event entry point rejects more than two events. Offsets must be
inside the block, source masks must be valid, and the top-level event offsets
must be strictly increasing.

The supported model paths have bounded additional work:

| Path | Event-specific work | DSP sample traversal |
|---|---|---|
| Modal | At most two allocator transitions; bounded four-voice note/frequency normalization | Existing full-block voice rendering; each Resonator consumes its block once |
| FM Voice | At most two trigger comparisons in the original sample loop | One original full-block FMVoice loop |
| String / Plucker | At most two trigger events; at most three spans | Comb/noise work covers each sample once; SVF spans are disjoint and total exactly the block length |
| No event | Existing `Part::Process()` path | Unchanged |

The event cursor does not call the whole Part once per event. FMVoice and
Resonator keep their original sample loops and full-block interpolators.
String continues to run once per block. Plucker is the only intentionally
span-rendered DSP helper; its span lengths sum to the original block length.

This establishes bounded iteration counts, not target cycle cost. In
particular, worst-case Plucker cost still depends on its SVF and comb work,
and Modal cost depends on the selected polyphony and resonator model.

## Target-side local scratch accounting

The pi32v2 target ABI uses 32-bit `size_t` and 32-bit float. Based on the
declared structures in `rings_voice_event_scheduler.h`, the relevant bounded
objects have these expected sizes (alignment included):

| Object | Count / shape | Expected bytes |
|---|---:|---:|
| `VoiceSpan` | one | 12 |
| `VoiceNoteChange` | one | 8 |
| `VoiceTimeline` | 3 spans + 4×4 note changes + counts | 184 |
| `Transition` | one | 12 |
| `VoiceFrequencyEvent` | one | 8 |
| `Resonator::FrequencyEvent` | one | 8 |

The Modal event path declares in `ProcessInternal()`:
- one `VoiceTimeline`: 184 bytes;
- two `Transition` values: 24 bytes;
- four `Resonator::FrequencyEvent` slots for each of four voices: 128 bytes;
- initial-frequency and event-count arrays: 32 bytes;
- Modal event flags and saved frequency/cutoff arrays: approximately 36 bytes.

That is approximately 404 bytes of explicitly identifiable Modal-event scratch
in the `ProcessInternal()` frame, before scalar locals, compiler spills,
callee frames, and any inlining effects. The small `State` and two `Event`
objects used while building the timeline add approximately 44 bytes within
the same function's conditional block. The actual compiler frame size may
differ due to optimization and register allocation.

The timeline builder also uses bounded temporary storage:
- `BuildVoiceTimeline()` holds a second `VoiceTimeline` (184 bytes) while
  validating and constructing its output;
- `BuildVoiceSpans()` uses three `VoiceSpan` values (36 bytes);
- `BuildVoiceFrequencyEvents()` uses four `VoiceFrequencyEvent` values
  (32 bytes).

These temporaries are in separate call paths; they must not all be added to
the `ProcessInternal()` frame as though they were simultaneous locals. A
conservative nested-call estimate for the timeline-build path is roughly
404 + 44 + 184 + 36 = 668 bytes before wrapper/callee frames and compiler
spills. This is an analytical estimate, not a measured stack high-water mark.

The FMVoice and Plucker renderer-local event arrays each contain at most two
small event records. The Plucker cursor uses a bounded loop and a lambda with
no dynamic allocation. No variable-length arrays, heap allocations, full
Part copies, or full transaction copies were found in these event-render
helpers.

## Existing compiler guard and its limitation

`tools/check_upstream_dsp_compile.py` compiles the generated target overlay
with `-Wframe-larger-than=1024`, including the no-`TEST` link-object
compilation. This is a useful guard against an individual oversized compiler
frame.

It is not a stack-usage report:
- it does not print per-function frame sizes;
- it does not calculate nested call-chain high-water;
- it does not include interrupt entry/context or unrelated audio call frames;
- the flag is a warning threshold, not proof of the actual runtime stack margin.

The current code therefore has a bounded static scratch estimate and an
individual-frame warning, but not a target stack high-water measurement.


## Toolchain compatibility correction

The repository's pinned installer explicitly identifies the production compiler
as JieLi Clang 4.0.1 (`tools/get_toolchain.sh`). Do not add
`-fstack-usage` to this compiler invocation on the assumption that it is
supported. Upstream LLVM/Clang's implementation of the GCC-compatible
`-fstack-usage` option was reviewed and landed in 2021, well after the Clang
4.0.1 toolchain generation. The modern Clang command-line reference therefore
does not establish support in this older vendor compiler.

The earlier recommendation to add `-fstack-usage` directly to the PI32v2
build is withdrawn pending an actual feature probe against the pinned binary.
A probe should be isolated and non-fatal: compile a tiny target translation
unit with the flag, verify that a nonempty `.su` file is produced, and only
then enable report generation. Do not make the existing production compile
depend on an unverified option.

If the vendor compiler rejects the option, the next viable route is a
compiler-specific disassembly/frame analysis for PI32v2, cross-checked against
the emitted function prologues and call sites. That analysis must account for
register saves, outgoing argument areas, inlining, tail calls, and nested
interrupt/audio call chains; simply summing the largest `-Wframe-larger-than`
warnings is not a valid call-chain bound. Runtime stack watermarking remains
the strongest confirmation when safely instrumentable.

## CPU-cost bound and missing evidence

For a block of N samples and E events, with E <= 2:
- FMVoice trigger dispatch adds at most E event comparisons to its existing
  N-sample loop; it does not add another N-sample DSP pass.
- Resonator frequency dispatch adds at most E event comparisons/updates to
  its existing N-sample loop.
- Plucker executes at most E+1 spans. The sum of span lengths is N, so its
  comb/noise loop and SVF sample processing still cover N samples in total.
- Modal timeline preparation is bounded by two transitions and at most four
  voices with at most four note changes per voice.

This is a structural work bound only. It does not show the worst-case
instruction cost at 1/2/4 voice polyphony or prove the FM-1 audio deadline.
A cycle counter or target benchmark is still required.

## Recommended next measurement

1. Add a target compiler stack-usage report (for example, Clang
   `-fstack-usage`) to the existing pi32v2 compile diagnostic and publish the
   per-function `.su` records as an artifact or concise CI summary.
2. Include both `TEST` and production/no-`TEST` builds; the latter is the
   relevant firmware frame layout.
3. Inspect the complete CPU1 audio call chain, not only the largest individual
   frame. Include the interrupt wrapper and any audio mixer frames.
4. Measure runtime stack high-water on target with the worst supported
   polyphony and two events, if a safe instrumentation method is available.
5. Measure cycle cost for Modal 1/2/4 voices, FM Voice, and Plucker with zero,
   one, and two events. Compare against the existing Rings block baseline.

Until those measurements exist, do not widen the two-event bound or claim
hardware real-time headroom. The event API should remain a bounded DSP
integration seam, not be connected to unreviewed producer traffic.
