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


## CPU0 interrupt stack chain: source-confirmed wrapper and nesting

The FM-1 BSP is a pinned submodule at
`hugelton/felucca-bsp@9670b5d34082700d0a7413eb6264abe1756c0ece`.
Its `chip/fm1_isr.S` defines both audio and TIMER5 wrappers with the same
`FM1_ISR` macro:

- Push `{psr, rets, reti}`: 3 × 4 = 12 bytes.
- Push `{r3-r0}`: 4 × 4 = 16 bytes.
- Call the C body.
- Pop the two groups and return with `rti`.

Thus each wrapper contributes 28 bytes of explicit saved-register frame,
excluding the C body's own frame and any architecture exception-entry state.

The audio path is source-confirmed as:

`isr_alnk0` → `fm1_alnk0_irq` → `audio_block` →
`mix_block` → `mix_part` → `track_render` → engine render.

The Rings consumer, when connected, belongs below the CPU0
`mix_part/track_render` engine-render path. It must not be moved to CPU1:
the existing RIC guard excludes Rings from the second-core part mask.

The interrupt nesting is material to peak stack:
- TIMER5 has higher priority than ALNK0.
- `fm1_alnk0_irq` sets `felucca_dbg.in_audio` before rendering.
- A nested `fm1_timer5_irq` performs input/tick work and, when enabled,
  services USB audio before returning.
- TIMER5's wrapper therefore adds another 28-byte explicit saved-register
  frame above the interrupted audio call chain, plus its C body and any
  nested USB service calls.
- TIMER5 returns early while `in_audio` is set, so the normal deferred
  `usb_poll()` path is not part of this nested call chain.

The audio half renders multiple `CTL` blocks inside one ALNK0 interrupt.
Those calls are sequential, not recursive; the deepest per-block engine path
is the relevant C call chain. The maximum stack point may instead occur while
TIMER5 preempts that path.

This makes a standalone Rings helper frame estimate insufficient. The
measurement target is the maximum of:
1. ALNK0 wrapper + `fm1_alnk0_irq` + audio/mix/part/engine chain;
2. that same chain interrupted at its deepest point by TIMER5 wrapper +
   `fm1_timer5_irq` + optional `uac_service()` chain.

The current repository's ELF disassembly is produced by
`tools/build.py` as `build/felucca.dis`; the Rings link diagnostic also
copies the corresponding ELF symbols and map. That disassembly is a useful
input for a future PI32V2-aware frame analyser, but the current checked-in
pipeline does not yet emit reliable per-function stack sizes or prove the
nested high-water mark. No stack total is claimed here.

## Measurement implementation constraints

A future analyser must use the actual linked production ELF, not only
isolated Rings objects, because inlining and link-time layout affect the
real call graph. It must identify function entry/prologue stack deltas,
saved-register pushes, fixed local allocations, and call edges, and then
evaluate the two interrupt scenarios above. It must also treat indirect
calls and assembly wrappers explicitly. A naive sum of every function's
largest observed stack adjustment would overestimate unrelated branches;
a naive largest-frame-only report would miss nested calls.

Before automating the parser, capture and manually validate representative
PI32V2 disassembly for `isr_alnk0`, `fm1_alnk0_irq`,
`audio_block`, `mix_block`, `mix_part`, `track_render`,
`fm1_timer5_irq`, and `uac_service`. Until that decoder is proven against
the emitted instruction forms, source-level frame estimates and the 1,024-byte
warning remain screening evidence only.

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

1. First run an isolated, non-fatal feature probe against the pinned JieLi
   compiler for `-fstack-usage`; only enable per-function `.su` reporting if
   the probe succeeds and produces a nonempty report. Otherwise use the
   PI32V2 disassembly/frame-analysis route described above.
2. Include both `TEST` and production/no-`TEST` builds; the latter is the
   relevant firmware frame layout.
3. Inspect the complete CPU0 audio call chain, not only the largest individual
   frame. Include the interrupt wrapper and any audio mixer frames.
4. Measure runtime stack high-water on target with the worst supported
   polyphony and two events, if a safe instrumentation method is available.
5. Measure cycle cost for Modal 1/2/4 voices, FM Voice, and Plucker with zero,
   one, and two events. Compare against the existing Rings block baseline.

Until those measurements exist, do not widen the two-event bound or claim
hardware real-time headroom. The event API should remain a bounded DSP
integration seam, not be connected to unreviewed producer traffic.


## First production-linked PI32V2 disassembly inspection

The diagnostic workflow completed successfully and uploaded the linked
PI32V2 disassembly as part of artifact
`rings-into-clouds-linker-diagnostics-3d71d36dc7838b600cc66c123b75089a3aab23ab`.
The inspected file is `rings-clouds.felucca.dis`, generated from the
no-`TEST` Rings/Clouds diagnostic ELF by the pinned JieLi toolchain. The
workflow's diagnostic link intentionally uses `--noinhibit-exec`: the
combined diagnostic image reports XIP overflow by 30,864 bytes. This is a
memory-diagnostic ELF, not a shippable firmware image. The separate lean
FM-1 firmware build succeeded and reported 16,388 bytes free RAM and
222,920 bytes free POOL; the diagnostic link reports 14,312 bytes free RAM
and 32,176 bytes free POOL. These are distinct build configurations and
must not be conflated.

The emitted PI32V2 syntax is now confirmed. Stack adjustments appear as
`sp += -N`; saved-register pushes use forms such as
`[--sp] = {rets, r15-r4}`; calls are explicit `call` instructions.
Representative entry frames from the linked disassembly are:

| Function | Saved registers | Fixed local allocation | Prologue total |
|---|---:|---:|---:|
| `isr_alnk0` assembly wrapper | 28 B (`psr, rets, reti` and `r3-r0`) | 0 B | 28 B |
| `fm1_alnk0_irq` | 52 B (`rets, r15-r4`) | 92 B | 144 B |
| `mix_part` | 52 B (`rets, r15-r4`) | 132 B | 184 B |
| `fm1_timer5_irq` | 52 B (`rets, r15-r4`) | 28 B | 80 B |
| `uac_service` | 32 B (`rets, r10-r4`) | 0 B | 32 B |
| Rings `Part::ProcessWithStrumEvents` | 52 B (`rets, r15-r4`) | 48 B | 100 B |
| Rings `Part::ProcessInternal` | 52 B (`rets, r15-r4`) | 676 B | 728 B |
| Rings `BuildVoiceTimeline` | 52 B (`rets, r15-r4`) | 216 B | 268 B |

These are directly decoded prologue deltas, not complete call-chain high-water
figures. In particular, `Part::ProcessInternal` has a substantial 676-byte
fixed local allocation before its saved-register area. The event wrapper
also has a 48-byte local allocation. The wrapper calls the internal processing
path, and that path calls `BuildVoiceTimeline` (whose 216-byte local frame
contains no further calls). The initial directly visible nested prologue subtotal for
that path is 100 + 728 + 268 = 1,096 bytes. A later path-sensitive follow-up
adds the nested `BuildVoiceSpans()` and `memcpy()` frames, refining the
visible timeline path to 1,204 bytes (see the later follow-up section). This is a
measured disassembly-derived subtotal for one nested path, not the complete
Rings or system stack high-water.

The linked image exposes `mix_part` and the interrupt bodies as named
symbols, but `audio_block`, `mix_block`, and `track_render` do not appear
as standalone disassembly labels in this optimized link. Their work is
inlined or otherwise not emitted as separately named functions in this ELF.
The audit therefore cannot yet claim a complete symbolic audio call graph
from this artifact. The assembly wrapper and the visible C function
prologues are manually validated against actual PI32V2 instructions; a
complete stack high-water still requires mapping inlined call paths, all
callee frames, indirect engine calls, and TIMER5 preemption at the deepest
audio point.

The CI run for this diagnostic completed successfully: target ABI probe,
pinned Rings/Clouds compile, standard FM-1 build/package, host regression
suite, target link diagnostic, lean build, and linker-diagnostic artifact
upload all passed. The target linker diagnostic's XIP overflow is expected
for the deliberately overlaid diagnostic link and is not a successful
production link. The normal lean firmware build passed independently.

No target stack watermark or cycle/deadline measurement is produced by this
artifact. Keep the two-event limit and do not infer hardware real-time margin
from the successful compile or these prologue figures.


### Important separation: current Rings ELF is not yet in the live audio call graph

The diagnostic ELF retains the Rings C ABI and DSP symbols for memory and
disassembly inspection, but the current firmware audio path does not call
`Part::ProcessWithStrumEvents()`. The Rings Part symbols and `mix_part`
therefore belong to separate call-graph components in this build. Do not add
their prologue sizes together as though Rings were already called from
`track_render()`; the required once-per-track stereo integration is still
unimplemented. The nested 100-byte event-wrapper frame and 728-byte
`ProcessInternal` frame are directly connected to each other, because the
disassembly shows calls from the wrapper to `ProcessInternal`, but neither is
currently nested under the live audio mixer.

The host regression log confirms 91 golden renders with zero changed or
missing renders, zero health failures, zero voice/routing failures, zero CPU
entries over budget, and zero crashes. The one-core and second-core-disabled
golden-render runs also passed. These are host/emulator regression results,
not target audio-cycle measurements.


## Deeper render and nested TIMER5 disassembly follow-up

A second pass over the same linked PI32V2 diagnostic ELF decoded the model
renderer entry frames and followed the String and interrupt call sites. These
are compiler-emitted prologue figures, not runtime high-water measurements.

| Function | Saved-register area | Fixed local allocation | Prologue total |
|---|---:|---:|---:|
| `Part::RenderModalVoice` | 52 B | 32 B | 84 B |
| `Part::RenderFMVoice` | 40 B (`rets, r12-r4`) | 16 B | 56 B |
| `Part::RenderStringVoice` | 52 B | 116 B | 168 B |
| `String::ProcessInternal<true>` | 52 B | 84 B initial | 136 B initial |

The String internal function then performs a further `sp += -404` adjustment
on its processing path. This is an additional 404-byte dynamic stack allocation
while its initial 136-byte frame is active, so the observed local peak for that
function is at least 540 bytes before any nested helper frame. The function
also contains a local outlined call site; its callee and exact active-path
relationship need separate decoding before a complete String high-water can
be stated. Do not simply add the String frame to every renderer path: it is
reached through the String renderer, and path-sensitive call-chain analysis is
still required.

The visible Rings render dispatch in `Part::ProcessInternal` calls the
FMVoice, String, and Modal renderers as separate model branches. Their entry
frames are therefore alternatives, not three simultaneously nested frames.
The directly measured renderer prologues are useful inputs to a path-specific
stack model, but they are not yet a complete model subtotal.

The TIMER5 disassembly resolves an earlier uncertainty: `fm1_timer5_irq`
does call `uac_service` at address `0x0200c11c`. The relevant entry frames
are 80 bytes for `fm1_timer5_irq` and 32 bytes for `uac_service`; the BSP
TIMER5 assembly wrapper adds its separately confirmed 28-byte save area.
The initial wrapper + handler + USB-service subtotal is 140 bytes before
accounting for the nested `sie_rd()` frame; the later path-sensitive follow-up
refines the deepest observed branch to 148 bytes. This is a nested-interrupt subtotal only; when TIMER5 preempts
audio, it must be added to the interrupted audio stack depth at that exact
preemption point. The call to `uac_service` is not evidence that every
TIMER5 path takes it.

No complete Rings model-path stack high-water or total preempted-audio stack
high-water is claimed. Continue to require target watermarking or a validated
path-sensitive stack analysis before changing event bounds or asserting
hardware margin.


### Plucker event branch and String-path comparison

The same linked disassembly also confirms the Plucker branch call structure
inside `Part::RenderStringVoice()`. The event helper has a 56-byte entry
frame (44-byte saved-register area plus 12 local bytes); its outlined span
lambda has a 60-byte frame (52 + 8); `Plucker::Trigger()` saves 20 bytes;
and the `Plucker::Process()` frame is 52 bytes. The event helper's lambda
and `Trigger()` calls are sequential phases. Its final `Plucker::Process()`
call is nested under the event-helper frame; the separate direct ordinary
`Plucker::Process()` call in `RenderStringVoice()` is an alternative branch.

Using the already measured enclosing wrapper/internal/renderer frames, the
visible Plucker subpaths are:

| Nested path | Subtotal |
|---|---:|
| Wrapper + Part internal + String renderer + event helper + span lambda | 1,112 B |
| Wrapper + Part internal + String renderer + event helper + Trigger | 1,072 B |
| Wrapper + Part internal + String renderer + event helper + final Plucker process | 1,104 B |
| Wrapper + Part internal + String renderer + direct ordinary Plucker process | 1,048 B |

The direct ordinary-path subtotal is 100 + 728 + 168 + 52 = 1,048 bytes: this call site bypasses the 56-byte event-helper frame. Inside the event helper, however, its final `Plucker::Process()` call is nested under the 56-byte helper frame, giving 100 + 728 + 168 + 56 + 52 = 1,104 bytes. These subtotals exclude any deeper helper or interrupt frames. They are below
the 1,552-byte event-enabled String processing path measured above, so the
String-processing path remains the larger directly observed branch in this
renderer. This comparison does not prove a complete maximum: other calls in
`ProcessInternal()`, outlined compiler paths, and asynchronous interrupt
preemption still require full path-sensitive analysis.


### Enclosing String path subtotal correction

The renderer-only 724-byte String subtotal above is not the complete nested
Rings path. The linked disassembly confirms that
`Part::ProcessInternal()` calls `Part::RenderStringVoice()`, which calls the
`String::Process()` dispatcher, which calls the event-enabled
`String::ProcessInternal<true>()` implementation. Including the already
measured enclosing frames gives this directly visible path subtotal:

| Active frame | Bytes |
|---|---:|
| `Part::ProcessWithStrumEvents` wrapper | 100 |
| `Part::ProcessInternal` | 728 |
| `Part::RenderStringVoice` | 168 |
| `String::Process` dispatcher | 16 |
| `String::ProcessInternal<true>`, including its later 404-byte allocation | 540 |
| **Subtotal** | **1,552** |

This is a path-specific lower bound from the observed prologues and the
additional in-function stack adjustment. It excludes any deeper helper frames,
architecture exception-entry state, and interrupt preemption. The
`BuildVoiceTimeline()` 268-byte call occurs on a separate earlier path within
`ProcessInternal()`; it is not added to this String-render subtotal because
that call returns before the renderer branch is entered. The 1,552-byte figure
must not be described as total Rings or system stack high-water.

The TIMER5 nested subtotal remains 140 bytes (wrapper + handler + visible
USB service frame). A theoretical preemption during the deepest String path
would add the active TIMER5 frames at that point, but a complete bound still
requires decoding all deeper callees and confirming the precise active
interrupt path. No target stack watermark is available.


### Path-sensitive model renderer frames

Following the renderer calls one level further gives these additional
compiler-emitted frames:

| Callee | Saved-register area | Fixed local allocation | Prologue total |
|---|---:|---:|---:|
| `String::Process` dispatcher | 12 B | 4 B | 16 B |
| `FMVoice::ProcessWithTriggerEvents` | 52 B | 96 B | 148 B |
| `FMVoice::Process` | 52 B | 76 B | 128 B |
| `Plucker::ProcessWithTriggerEvents` | 44 B (`rets, r13-r4`) | 12 B | 56 B |
| `Plucker::Process` | 52 B | 0 B | 52 B |
| `Resonator::ProcessWithFrequencyEvents` | 52 B | 56 B | 108 B |
| `Resonator::Process` | 52 B | 32 B | 84 B |

`String::Process` dispatches to exactly one of its two template
implementations. On the event-enabled path, the observed nested entry/local
subtotal is therefore 168 B (`Part::RenderStringVoice`) + 16 B
(`String::Process`) + 540 B (the `String::ProcessInternal<true>`
frame including its later 404-byte allocation) = 724 B, before any
additional callee or interrupt context. The Plucker event helper is called
earlier in the renderer and is a separate, sequential branch of work; its
52-byte frame is not added to the String processing subtotal.

The FM renderer's event-enabled branch has a directly visible subtotal of
56 B (`Part::RenderFMVoice`) + 148 B
(`FMVoice::ProcessWithTriggerEvents`) = 204 B. Its ordinary
`FMVoice::Process` branch instead gives 56 + 128 = 184 B.
The Modal renderer's frequency-event path has 84 B
(`Part::RenderModalVoice`) + 108 B
(`Resonator::ProcessWithFrequencyEvents`) = 192 B; its ordinary
Resonator path gives 84 + 84 = 168 B. These figures stop at the
listed callee boundary and exclude any deeper callees.

These path subtotals are more informative than adding all model renderer
frames together, but they still do not establish a complete Rings Part
high-water: the enclosing `ProcessInternal` frame, other calls in that
function, compiler-outlined code, and interrupt preemption must be included
in a complete path-sensitive analysis.


### Follow-up: corrected Plucker branch and deeper Modal/timeline callees

A branch-by-branch recheck of `Part::RenderStringVoice()` confirms that
the ordinary Plucker call at `0x2048798` is reached by the `else` branch
after the event-helper call at `0x204877c`. The ordinary call does not sit
below `Plucker::ProcessWithTriggerEvents()`. Its corrected visible nested
subtotal is therefore 100 + 728 + 168 + 52 = **1,048 bytes**. The
event-helper paths remain 1,112 bytes (helper + outlined span lambda) and
1,072 bytes (helper + Trigger), before deeper callees. This corrects the
previous 1,104-byte ordinary-path figure.

The Modal renderer's event-enabled branch calls
`Resonator::ProcessWithFrequencyEvents()`; the ordinary branch calls
`Resonator::Process()`. The event-enabled Resonator function has a 108-byte
entry/local frame and calls `Resonator::ComputeFilters()` on its coefficient
update paths. `ComputeFilters()` has a 56-byte entry/local frame. Where that
call is active, the visible nested subtotal including the enclosing Part
wrapper, Part internal frame, and Modal renderer is 100 + 728 + 84 + 108 +
56 = **1,076 bytes**. This is a branch-specific subtotal only; it excludes
any deeper math/library callees and interrupt context.

The timeline path also has deeper calls than the earlier 1,096-byte direct
subtotal showed. `BuildVoiceTimeline()` (268 bytes) calls
`BuildVoiceSpans()`, whose entry frame is 80 bytes (44 saved-register bytes
plus 36 local bytes); that helper calls `memcpy()`, which adds a 28-byte
saved-register frame. Including the enclosing 100-byte event wrapper and
728-byte `ProcessInternal()` frame gives a visible timeline-path subtotal of
100 + 728 + 268 + 80 + 28 = **1,204 bytes**. This call occurs before the model
renderer branch; it must not be added to the String or Modal renderer
subtotals as though all those frames overlap.

The target stack analysis remains incomplete. These figures are
disassembly-derived active-path subtotals, not runtime high-water marks;
deeper callees, compiler-outlined paths, architecture exception entry, and
TIMER5 preemption still require path-sensitive analysis or target watermarking.


### Resonator reconfiguration path

The `ProcessInternal()` disassembly also has a conditional call to
`Part::ConfigureResonators()`. Its entry saves 52 bytes and has no fixed
local allocation. On its String initialization branch it calls
`String::Init()`, whose entry saves 24 bytes and has no local allocation.
The visible nested subtotal for that branch is 52 + 28 + 24 = 104 bytes
(`ConfigureResonators` + `String::Init` + `memset`). Including the event wrapper
and enclosing Part frame gives 100 + 728 + 104 = **932 bytes**.

The other observed initialization calls are smaller at their entry boundary:
`Resonator::Init()` saves 16 bytes and `FMVoice::Init()` tail-transfers to
its initialization helper. The 904-byte figure is a reconfiguration-path
subtotal, not an addition to the normal event-renderer subtotals. It excludes
any deeper memset/library implementation frames and interrupt preemption.


### Further nested callees: limiter and String-render preparation

The full `ProcessInternal()` call-site scan confirms that the limiter is
called after the selected model renderer returns. `Limiter::Process()` has
a 428-byte entry/local frame (52 saved-register bytes plus 376 local bytes)
and no further calls in its body. Including the event wrapper and enclosing
Part frame gives a visible limiter path subtotal of 100 + 728 + 428 =
**1,256 bytes**. This is a distinct post-render path; it is not added to the
String renderer subtotal.

The String renderer also calls `Part::ComputeSympatheticStringsNotes()`,
whose frame is 88 bytes (52 saved-register bytes plus 36 local bytes) and
contains no further calls. Including the enclosing wrapper, Part internal,
and String renderer frames gives 100 + 728 + 168 + 88 = **1,084 bytes**.
The subsequent `sqrtf()` call tail-transfers to `__ieee754_sqrtf()`, whose
visible save area is 12 bytes; that separate path subtotal is 1,008 bytes.
Neither preparation call is nested under the later `String::Process()`
call, so neither is added to the 1,552-byte String-processing path.

`NoteFilter::Process()` has a 40-byte frame (24 saved-register bytes plus
16 local bytes), giving 100 + 728 + 40 = 868 bytes on its direct call path.
The event `ProcessBlock()` helper has a 56-byte frame (52 + 4) and no
further calls. Its enclosing direct subtotal is 884 bytes. These are below
the timeline and renderer paths above.

The largest directly observed Rings subpath in this pass remains the
1,552-byte String-processing path. The 1,256-byte limiter path is the next
largest among the newly decoded branches. This ranking is limited to the
decoded direct call paths; the String internal outlined call and deeper
math/library helpers still need path-sensitive inspection.


### Outlined String body and FM/Plucker helper callees

The outlined call at `String::ProcessInternal<true>() + 0x6D0` targets an
internal code address within the same function body. The target has no
independent saved-register prologue or local stack allocation; it reuses the
already-active String frame and the 404-byte in-function allocation. The
String internal function has no other external call instructions in its
emitted body. This resolves the previously noted outlined-call uncertainty:
no additional callee frame is visible at that internal call site, and the
1,552-byte enclosing String path subtotal is unchanged by it.

The FMVoice event helper calls `Follower::Process()` and `powf()` on
separate paths. `Follower::Process()` has a 64-byte frame (52 saved-register
bytes plus 12 local bytes) and no deeper calls. The `powf()` wrapper tail
transfers to `__ieee754_powf()`; its frame is 24 bytes, and its nested
`scalbnf()` path adds a 4-byte saved-register frame before a leaf
`copysignf()`. Thus the deeper FM event path is bounded by the Follower
branch at 100 + 728 + 56 + 148 + 64 = **1,096 bytes**, while the powf /
scalbnf branch subtotal is at most 100 + 728 + 56 + 148 + 24 + 4 =
**1,060 bytes**. These decoded FM paths remain below the 1,552-byte String
processing path.

The Plucker event helper's three `__fpclassifyf()` calls are leaf routines
with no stack prologue. Its outlined span lambda has a 60-byte frame and its
`Trigger()` call has a 20-byte saved-register frame; these are separate
sequential phases. The event helper's final `Plucker::Process()` call is
nested under its 56-byte frame, giving 1,104 bytes. The event-helper + lambda
path remains 1,112 bytes and the event-helper + Trigger path remains
1,072 bytes. The separate direct ordinary Plucker branch remains 1,048 bytes.


### Current CPU0 mixer call site and indirect engine callbacks

The linked diagnostic disassembly resolves the live CPU0 mixer entry more
precisely. Inside `fm1_alnk0_irq()`, the CPU0 track loop calls
`mix_part()` at `0x0200a3c2`. The active explicit prologue subtotal at
that point is:

| Active frame | Bytes |
|---|---:|
| ALNK0 assembly wrapper | 28 |
| `fm1_alnk0_irq()` | 144 |
| `mix_part()` | 184 |
| **Visible subtotal before engine callback** | **356** |

The optimized ELF does not emit separate labels for `audio_block()`,
`mix_block()`, or `track_render()`; their work is folded into the linked
audio path. The `mix_part()` body contains five indirect engine callback
sites. Matching the emitted offsets and argument setup to `voice.c` identifies
them as:
- `e->block(t)` at `0x02007948`, once per track block;
- `e->done(t, v)` at `0x020079f2`, on the active-voice path;
- `e->amp(t, v, env)` at `0x02007a58`, when supplied by the engine;
- `e->render(t, v, out, n, &m)` at `0x02007c1a`, per active voice;
- `e->post(t, out, n)` at `0x02007c54`, once after the voice loop.

The 356-byte figure stops before whichever indirect callback is active. Its
callee frame depends on the selected engine and callback implementation, so
it is not a complete live audio stack subtotal. A future Rings integration
must account for the new callback/consumer frame at the actual insertion
point, and must not assume that the current mono per-voice callback frame is
the same as a once-per-track stereo Rings call.

The same `mix_part()` symbol is also called from `c1_parts()` on the
second-core worker path. That is a separate CPU1 call chain; the Rings
partition guard excludes Rings from that worker's part mask. The CPU0 call
above is therefore the relevant production insertion path for Rings.

If TIMER5 preempts the CPU0 path at this mixer point and takes the deepest
observed USB-service branch, its visible 148-byte nested subtotal would sit
above the 356-byte wrapper/handler/mixer subtotal, before the active indirect
engine callback frame. This gives 504 bytes plus that callback frame,
excluding architecture exception-entry state and any deeper callees. It is a
conditional scenario, not a measured maximum stack watermark.


### TIMER5 USB-service branch: final nested leaf accounting

The TIMER5 call-site inspection confirms that `uac_service()` is reached on
the USB service branch after the CDC OUT transfer handling. Within
`uac_service()`, `sie_wr()` is a leaf with no stack prologue, while
`sie_rd()` saves `rets,r4` for an 8-byte frame and has no deeper calls.
Thus the deepest observed USB-service subpath is 80 bytes for
`fm1_timer5_irq()` + 32 bytes for `uac_service()` + 8 bytes for
`sie_rd()` + 28 bytes for the TIMER5 assembly wrapper = **148 bytes**.
The previous 140-byte subtotal omitted the 8-byte `sie_rd()` frame.

On the CPU0 mixer path, a TIMER5 preemption taking this deepest observed
USB-service branch would therefore produce 356 + 148 = **504 bytes** of
visible wrapper/handler/mixer/USB-service frames, before the selected engine
callback frame. This remains conditional on the interrupt arriving at that
point and taking the USB-service branch; it excludes architecture exception
entry, other TIMER5 paths, and any unaccounted nested callees. It is not a
runtime stack watermark.


## Confirmed CPU0 supervisor-stack reservation and watermark feasibility

The linked FM-1 application linker script reserves two CPU0 stack regions,
separated by 256-byte write-protected guard bands:

| Region | Address range | Capacity |
|---|---|---:|
| User stack | `_ustack_lo` through `_ustack_top` | 24,320 bytes |
| Supervisor stack | `_sstack_lo` through `_sstack_top` | 7,936 bytes |

The exact linker symbols are in `firmware/app.ld`. The pinned BSP startup
assembly `chip/crt0.S` sets `sp = _ustack_top` and
`ssp = _sstack_top`. The BSP guard header
`chip/fm1_guard.h` explicitly documents that the main loop/tasks run on the
user stack and interrupts run on the system/supervisor stack. Its stack-limit
guard already covers both stack-pointer windows, while the linker write guards
protect the 256-byte gaps.

Therefore the relevant runtime watermark for the CPU0 audio/TIMER5 nesting
audit is the **7,936-byte supervisor stack**, not the 24,320-byte user stack.
This is reserved capacity only; it is not a measured free-space margin.

A low-risk diagnostic watermark is feasible in principle: while interrupts
are still disabled, after ordinary boot initialization but before
`fm1_irq_enable_all()`, fill only
`[_sstack_lo, _sstack_top)` with a sentinel. The BSP confirms this stack is
used by interrupts, while the main boot code runs on the user stack. A
main-loop/console diagnostic can later scan from the low end to find the
first overwritten word and report the minimum observed supervisor SP / peak
use. The scan must not run in the audio ISR, and the guard bands must remain
untouched. This proposal has not been implemented or tested on hardware.

The existing exception path records the interrupted `ssp` in
`fm1_crash_ctx`, but that is crash-only evidence and does not replace a
normal-operation watermark. No runtime instrumentation, firmware source
change, flash, or hardware test was performed in this audit step.


### Compiler capability probe added

A non-fatal, isolated probe now lives at
`tools/probe_pi32v2_stack_usage.py` and is included in
`.github/workflows/fm1-build.yml` immediately after toolchain setup. It
compiles a temporary PI32V2 C translation unit with `-fstack-usage`, checks
for a nonempty `.su` report, and distinguishes supported, unsupported, and
inconclusive outcomes without failing the firmware build. It does not change
production compiler flags or firmware sources.

The probe has been committed, but no workflow result for that commit is
available yet. Until the pinned compiler actually produces a report, treat
`-fstack-usage` support as unknown and continue to rely on the existing
disassembly audit plus the proposed runtime watermark. Even a successful
`.su` probe would provide per-function usage only; it would not by itself
resolve nested call paths or interrupt preemption.


The CI capability probe completed against the pinned production toolchain:
`STACK_USAGE_PROBE: unsupported`; Clang reports
`unknown argument: '-fstack-usage'`. The probe step itself passed because
unsupported compiler functionality is an expected non-fatal result. Per-function
`.su` output is therefore unavailable from this compiler; continue with
disassembly-derived frame analysis and pursue a runtime supervisor-stack
watermark for actual high-water evidence.


### Opt-in CPU0 supervisor-stack watermark implementation

An opt-in diagnostic is now implemented behind
`FELUCCA_STACK_WATERMARK_DIAG=1` (default 0). The existing console code
fills the CPU0 supervisor stack from `_sstack_lo` up to, but not including,
`_sstack_top` with a sentinel before `audio_init()`, USB/timer startup, and
the later global interrupt enable. The main loop runs on the separate user
stack, so this initialization does not overwrite its active C stack. It does
not touch either 256-byte guard band.

The read-only console `status` response then reports
`cpu0_sstack_used` and `cpu0_sstack_free`. The scan runs in the main-loop
console, never in an interrupt. The mark is monotonic: overwritten sentinel
words remain overwritten, so repeated status reads retain the deepest observed
stack use since boot. As with other stack-fill watermarks, it is a sampled
high-water indicator; read it after representative worst-case audio, USB,
MIDI, UI and TIMER5 activity. It does not by itself prove all future paths
safe, and no hardware measurement has yet been made.

The flag is passed through `tools/build.py`; ordinary firmware builds leave
the diagnostic disabled. The source change does not increase the production
audio call path or change event limits.
