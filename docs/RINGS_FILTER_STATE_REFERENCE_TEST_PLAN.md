# Rings Filter-State Reference and Adversarial Test Plan

Status: audit and test design only. No production DSP, overlay or test code changed in this commit.

Pinned source:
- Rings: `pichenettes/eurorack` `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- stmlib: `pichenettes/stmlib` `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`

## Findings that change the test approach

The pinned stmlib filter header already exposes read-only `lp()` and `bp()` accessors on `NaiveSvf`, so Follower's two filter states can be observed without changing its filter arithmetic if test-only accessors are added to Follower.

The other relevant state is private:
- `Svf`: `state_1_`, `state_2_` private; public getters expose coefficients only.
- `OnePole`: `state_` private.
- `DCBlocker`: previous input `x_` and output `y_` private.
- Rings `DampingFilter`: two FIR history samples `x_`, `x__`, plus damping/brightness interpolation state.
- `Resonator`: array of 64 SVFs private; `ComputeFilters()` determines active mode count.
- `String`: private IIR damping SVF, DC blocker, DampingFilter, dispersion noise, source phase, interpolation samples and bridge curvature.
- `Plucker`: private SVF, comb delay, remaining-noise count and comb parameters.
- `FMVoice`: private envelopes, gain, FM amount, carrier/modulator phases, feedback sample and previous parameter values.
- `Follower`: two NaiveSvfs, three detector envelopes and centroid are private, although the NaiveSvf itself has read-only lp/bp accessors.

The current source already exposes enough read-only information for part of the reference harness; the missing accessors should be added only to generated host-test copies under `#ifdef TEST`. Do not add public production getters or per-sample telemetry yet.

## Reference snapshot format

The host-only test snapshot should record raw state, not prematurely compress it into one scalar. This lets the test harness evaluate alternative norms and detect an incomplete state inventory.

Suggested test-only snapshots:

| Component | Raw fields to capture |
|---|---|
| SVF | state_1, state_2 |
| OnePole | state |
| DCBlocker | previous input, previous output |
| DampingFilter | x, x__, damping, brightness and increments |
| Resonator | active mode count and both state values for each active mode |
| String | main/stiffness delay arrays; FIR history; IIR SVF; DC blocker; dispersion noise; src phase; OUT/AUX interpolation samples; bridge curvature |
| Plucker | comb delay array; SVF states; remaining_samples; comb period/gain |
| FMVoice | envelopes, gain, fm amount, previous sample, phase words, previous/current parameter values |
| Follower | both NaiveSvf lp/bp pairs; detector[3]; centroid |

Capture at block boundaries before and after each Process call. Do not put snapshots on the target audio path. Test-only full delay scans and raw state copies are allowed in the host harness.

## Adversarial test matrix

### 1. Delay energy hidden from current output

For String and Plucker:
- excite the model, then render zero input;
- select a read phase/delay where the current output is small while substantial samples remain elsewhere in the circular buffer;
- confirm full-buffer energy remains nonzero;
- continue rendering and verify that later output can exceed the current block's peak;
- repeat across pointer wrap, fractional delay, Hermite reads where used, and Allpass writes.

A state metric that only sees the current tap or current output must fail this test.

### 2. Modal cancellation

Excite multiple active resonator modes with a fixture that produces partial cancellation in the summed OUT/AUX signal.
- Record per-mode SVF states and output peak/RMS.
- Confirm that small summed output does not imply small individual mode state.
- Continue with zero input and verify whether the modes later become observable as parameters/interference evolve.

The test should search deterministic seeds and parameter combinations rather than assume a hand-picked phase arrangement always cancels.

### 3. String filter memory

For String-family models:
- excite FIR damping history and IIR damping SVF state;
- stop external input and capture state while output is momentarily small;
- vary damping/brightness only through supported control changes and verify the metric remains conservative;
- cover dispersion enabled and disabled, low-pitch source-ratio path, stiffness allpass activity, and bridge interpolation.

The two delay buffers are not the whole String state.

### 4. Plucker noise counter versus comb tail

Trigger a Plucker and run until `remaining_samples_ == 0`.
- Confirm comb-buffer energy and SVF state can remain nonzero.
- Verify the test never treats the counter reaching zero as quiescence.
- Trigger again during a tail and ensure all accumulated state remains represented.

### 5. FM envelope, feedback and follower memory

For FM Voice:
- trigger, then remove all external excitation;
- capture amplitude/brightness envelopes, gain, FM amount, previous feedback sample, follower filter state, detector envelopes and centroid;
- find a block where OUT/AUX is very small but one or more state fields remain capable of influencing later output;
- test high feedback settings and the full supported damping/brightness domain;
- ensure phase-only activity with zero amplitude is not incorrectly treated as audible, but feedback/envelope state is not omitted.

### 6. Part shared state and transitions

Exercise:
- excitation filter/DC-blocker residue;
- note-filter state;
- limiter gain follower after a loud transient;
- rapid model switch and polyphony change;
- disable during a tail, then continue rendering;
- retrigger while draining;
- route disable/re-enable and project reset.

The limiter may not generate a tail, but a residual gain-control state can alter the first samples after route re-enable. Decide whether seamless handoff requires waiting for or explicitly resetting it; do not conflate that policy with resonator quiescence.

## Norms to evaluate, not assume

For each captured state class, evaluate:
- max absolute state component;
- sum of squares / Euclidean norm;
- component-wise weighted norm using known coefficient/gain bounds.

No single norm should be accepted because it is convenient. A valid metric must be shown to bound future output for the supported parameter range, including time-varying parameter updates. If a rigorous gain bound is unavailable, that state category remains a hard blocker and the Part cannot report quiescent.

For delay lines, rolling sum-of-squares must match the full scan within a documented floating-point tolerance after every write in the host test. For filters, state snapshots provide the reference dataset; production accumulation should not begin until the relationship between state and future output has been validated.

## Host harness placement

Use the existing pinned-source Rings host harness and its generated overlay tree. The existing Part host test already constructs real `rings::Part` objects, configures the five retained models, renders deterministic blocks and checks no-event equivalence and sample-positioned events.

The proposed work should be additive:
1. Add `#ifdef TEST` snapshot accessors to generated copies of stmlib/Rings headers via a separate, narrowly scoped host-test overlay.
2. Add a dedicated `tests/rings_drain_state_test.cc`; do not overload the sample-event regression test.
3. Keep the test harness on the normal float delay-line type. Do not use the compact Q3.13 String substitution from the target size probe.
4. Use fixed seeds and deterministic fixtures. Report peak output, RMS output, per-class state metrics and later-emergent output.
5. Run sanitizers if the existing host harness supports them; no target benchmark is implied by a host test pass.

The current Part host test includes the product overlay that removes String-and-Reverb and uses the no-reverb Part initialization signature. Reuse that exact source overlay sequence so the test covers the five-model product build, not unmodified sixth-model upstream code.

## Acceptance gates before any production telemetry

- Every active state field above is captured or explicitly justified as non-emitting.
- Adversarial tests demonstrate at least one case where output peak/RMS under-reports stored state for each relevant family.
- No test case produces output above the chosen audibility threshold after a proposed quiescent result.
- Delay rolling sums agree with full scans through wrap, reset and long feedback runs.
- Metrics remain conservative under supported parameter changes, not just fixed settings.
- Target measurements establish added cycles and RAM independently of Harbour emulator ticks.
- Until all gates pass, drain query must remain false / unavailable; continuous rendering remains the safe policy.

## Scope guard

This plan does not edit producer-owned MIDI/sequencer files, production DSP, audio routing, CPU dispatch, target budgets or baselines. It does not change track count, add the retired String-and-Reverb model, authorize CI threshold changes, merge, release, flash or install firmware.

## Host integration checkpoint — 2026-12-18

The generated-copy filter-state accessor overlay is now wired into
`.github/workflows/rings-part-host.yml` on the audio-consumer branch.

Run:
- Workflow run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50272225632
- Commit: `ccbcd170af6abba46331a6edbf77a78b176e8971`
- Overall result: failed at the later producer-owned sequencer owner transaction test.

Verified successful steps before that unrelated failure:
- Created a temporary copy of pinned `stmlib/dsp` and applied the TEST-only
  accessors to that copy.
- Compiled and ran `rings_filter_state_accessors_test.cc`.
- Compiled the real Rings DSP with the generated stmlib include root.
- Ran the pinned Rings equivalence tests successfully.

The failure occurred at workflow step 34,
`Compile and run sequencer owner transaction adapter tests`. The subsequent
ARP/Marbles and later test steps were skipped. This checkpoint does not establish
that those skipped tests pass, and it does not validate any Part-level drain
metric. The producer-owned test and its source files remain outside the audio
consumer change scope.

Next acceptance work remains the dedicated Part-level adversarial suite:
delay energy hidden from current output, Modal per-mode cancellation, and the
Plucker comb tail after `remaining_samples_` reaches zero. These require
read-only snapshots of Rings-owned private state in a generated host-test copy;
the current overlay exposes only stmlib filter state. No production telemetry,
quiescence decision, or target performance claim is justified by this run.

## Follow-on source inspection — generated Rings-owned snapshots

Inspection of the exact pinned upstream headers clarifies the smallest safe
host-only seams. The current stmlib overlay is not sufficient for the planned
adversarial cases, but the required private fields are reachable through
narrow read-only accessors inserted into generated copies:

- `stmlib::DelayLine<T, N>` (`stmlib/dsp/delay_line.h`): expose a TEST-only
  full-buffer sum-of-squares, maximum absolute sample, and optionally indexed
  sample read. This is the reference oracle only; it must not be used on the
  target audio path. Keep the line and pointer private.
- `rings::String` (`rings/dsp/string.h`): expose TEST-only main and stiffness
  delay-line references or their full-buffer sum-of-squares; expose the
  existing filter snapshots and scalar/interpolation residue separately.
  `mutable_string()` already exposes the main line, but not stiffness.
- `rings::Plucker` (`rings/dsp/plucker.h`): expose comb full-buffer energy,
  `remaining_samples_`, and the SVF state through TEST-only accessors.
- `rings::Resonator` (`rings/dsp/resonator.h`): expose active mode count and
  per-mode SVF state. `resolution_` is not necessarily the active count;
  the authoritative count is the value returned by `ComputeFilters()`, so
  the overlay should add a TEST-only cached last-computed count only if source
  inspection proves no existing stable count can be queried. Do not infer it
  from resolution.
- `rings::Part` (`rings/dsp/part.h`): expose only the active model's
  relevant arrays and shared excitation/DC-blocker/note-filter/limiter state.
  Avoid a broad raw object dump or changing member layout.

Important implementation constraint: these headers are included by pinned
Rings translation units. Merely putting copied headers first on the include
path is not enough if their quoted includes resolve against a mismatched tree.
The next overlay should therefore copy the complete
`third_party/eurorack/rings/dsp` header/source directory into a temporary
generated Rings tree, apply narrowly scoped edits there, and compile the host
tests against that generated tree plus the existing pinned resources. The
pinned checkout remains the reference and is never edited by the overlay.
The overlay must verify the exact pinned submodule revisions before copying.

The first adversarial test should be deliberately narrow and deterministic:
Plucker counter expiry. Trigger one Plucker, process until
`remaining_samples_ == 0`, then assert that the comb buffer or SVF still
contains nonzero state. This directly falsifies the tempting but invalid
counter-only quiescence rule. Follow with a String main/stiffness delay-energy
fixture, then Modal per-mode versus summed-output cancellation. None of these
tests may declare the Part quiescent; they validate that candidate state
observables are not omitted.

No implementation or test result is claimed by this source-inspection note.


## Plucker counter-expiry host result — 2026-12-18

The first adversarial test is now implemented and passed in the pinned
Rings host workflow.

- Workflow run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50275344954
- Commit tested: `2ed054f6f1014c8d32e7c0957b2bc55e6ed53bbb`
- Step 20, generated Rings/stmlib host tree preparation: passed.
- Step 21, `Compile and run Plucker comb-state-after-counter-expiry test`: passed.
- The test seeds the stmlib PRNG, initializes and triggers a real
  `rings::Plucker`, renders blocks until its TEST-only
  `HostRemainingSamples()` reports zero, and verifies that the full comb
  delay buffer still has finite, nonzero sum-of-squares.
- This is direct host evidence that `remaining_samples_ == 0` does not imply
  an empty Plucker comb state. It does not establish a complete Plucker
  quiescence metric: the SVF, other Part state, parameter changes and
  future-output bound still need validation.

The overall workflow later failed at step 36,
`Compile and run sequencer owner transaction adapter tests`, which is
producer-owned and outside this branch's audio-consumer scope. The Plucker
test itself and all preceding listed host steps passed. No producer-owned
source was changed to address that failure.

Next: build the String main/stiffness delay-energy adversarial fixture using
the same generated-copy isolation. Do not promote the comb sum-of-squares
probe into production telemetry or a quiescence decision.


## String delay-state host result — 2026-12-18

The String delay-energy fixture now passes in the pinned Rings host workflow.

- Workflow run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50276390606
- Commit tested: `d6e353f6f24b798c84a7e29abc2ac64fea51ebf5`
- Generated Rings/stmlib host tree preparation: passed.
- Plucker comb-state-after-counter-expiry test: passed.
- String delay-state-after-zero-input test: passed.
- The String fixture initializes a real `rings::String` with dispersion enabled,
  injects an impulse, then processes eight 64-sample zero-input blocks. Both
  the full main delay and stiffness delay buffers retain finite, nonzero
  sum-of-squares.
- The first attempt failed at link time because the test omitted the pinned
  `stmlib/dsp/units.cc` pitch-ratio lookup tables. The host workflow now links
  that source; no DSP code was altered.

The overall workflow later fails at
`Compile and run sequencer owner transaction adapter tests`, a producer-owned
step outside this branch's scope. Both drain-state tests passed before it.

These results establish that neither delay buffer can be omitted from a
String-family drain-state inventory. They do not prove that delay energy alone
bounds future output or that the complete String/Part state is quiescent.

Next: add a deterministic Modal test comparing per-mode SVF state with the
summed output, searching reproducible fixtures for cancellation. Continue to
keep all state probes in generated host copies and do not add production
telemetry or a quiescence decision.


## Modal state-persistence host result — 2026-12-18

The first Modal experiment tested whether a deterministic fixture could find a
quiet summed-output block while material per-mode state remained. It did not:
the measured maximum output peak was approximately 1.009, so no cancellation
case met the quiet-output threshold. That experiment is not evidence of
cancellation and the threshold was not weakened.

The test was then narrowed to the claim supported by observation: persistence
of Modal per-mode SVF state during zero-input rendering.

- Workflow run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50281858324
- Commit tested: `304e5bef56640c9709cce2574eb5e4f061b03a13`
- Generated host-tree preparation: passed.
- Plucker comb-state-after-counter-expiry test: passed.
- String delay-state-after-zero-input test: passed.
- Modal per-mode state-persistence test: passed.
- Modal fixture: impulse excitation followed by 256 zero-input blocks.
- Reported Modal state: maximum energy `0.573758328`, final energy
  `0.000158859179`, maximum absolute state `0.150330245`.

This proves that Modal per-mode SVF state persists through the tested
zero-input interval. It does not prove that summed output cancellation hides
that state, nor that the state can produce later audible output under changing
parameters. The cancellation adversarial case remains open.

The host workflow later failed at the separate sequencer owner transaction
adapter compile because `-Werror=misleading-indentation` flagged
`firmware/src/rings_seq_owner_transition.h:106-107`. That file/test is outside
the current audio-consumer test scope; it was not modified.

The FM-1 build and regression workflow for the same commit passed:
https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50281858357

## Current evidence boundary

Four independent host probes now pass: Plucker comb state after its noise
counter expires, String main/stiffness delay state after zero-input rendering,
Modal per-mode SVF state persistence, and FM Voice envelope/feedback/follower
state persistence. These are state-inventory findings,
not a complete drain metric. No production quiescence API, telemetry,
threshold, reset policy, or target performance claim is justified yet.

Next work should extend the state inventory to FM Voice and shared Part state,
then revisit adversarial future-output/cancellation tests. Keep all probes in
generated host copies and preserve continuous rendering as the safe policy
until every relevant state class and parameter-change path is covered.


## FM Voice state-persistence host result — 2026-12-18

The generated-copy FM Voice probe now compiles and passes.

- Workflow run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50289562187
- Commit tested: `6cee35f83a6a0d6436a6014bbb0b1b4fc52eef0a`
- Plucker, String and Modal probes: passed.
- FM Voice probe: passed.
- Fixture: trigger a real `rings::FMVoice`, inject an impulse, then render
  256 zero-input blocks while observing TEST-only amplitude/brightness
  envelopes, gain, FM amount, previous feedback sample and Follower state.
- Maximum internal state energy: `14.9733408`.
- Final internal state energy: `2.38511681`.
- Maximum output peak: `1.45311487`.

This establishes persistence of the observed FM Voice state through the tested
zero-input interval. It does not establish a quiet-output cancellation case,
a bound on future output under parameter changes, or a complete FM Voice/Part
quiescence metric. Oscillator phase alone is not included as audible tail
energy.

The host workflow overall failed later at the separate producer-owned
sequencer owner transaction adapter compile:
`firmware/src/rings_seq_owner_transition.h:106`, flagged by
`-Werror=misleading-indentation`. This audit did not modify that file.
The FM-1 build/regression run for this commit is separate and must be checked
independently.

The initial FM Voice host attempt exposed literal backslash-n sequences in
the generated accessor strings. The generator was corrected in commit
`6cee35f83a6a0d6436a6014bbb0b1b4fc52eef0a`; the successful probe above
confirms the generated accessors now compile and execute.

Next: inventory and probe shared `Part` state (excitation filtering,
note-filter state, voice allocation and limiter gain follower), then
Sympathetic and Quantized Sympathetic multi-string aggregation. Keep all
instrumentation in generated host copies. Do not add production quiescence
APIs or infer a target cost from host measurements.


## Shared Part state inventory — source inspection — 2026-12-18

Inspected the exact pinned `rings::Part` implementation at the configured
eurorack revision. This is an inventory only; no production code was changed.

| State / storage | Owner and behavior | Drain implication |
|---|---|---|
| Excitation SVF | `excitation_filter_[kMaxPolyphony]`; processed in Modal and String-family renderers. FMVoice currently receives `resonator_input_` directly and does not pass through this filter. | Must include filter residue for Modal/String-family voices. |
| Excitation DC blocker | `dc_blocker_[kMaxPolyphony]`; processed by String-family rendering after excitation filtering and Plucker mix. | Its two-sample memory is independent of the String delay buffers and Plucker comb. |
| Note filter | One shared `note_filter_`; `Process()` runs once per Part block before voice rendering. | Note/control transition state is shared across voices and model changes; decide whether its residual affects future excitation before excluding it. |
| Limiter | One shared `limiter_`; always processes final OUT/AUX for non-bypassed blocks, across product models. | Gain follower/recovery state can affect output after a route resumes, even if it is not itself a resonator tail. |
| Voice allocation | `active_voice_`, `num_voices_`, `step_counter_`, `note_[kMaxPolyphony]`, `polyphony_`. | These are control/allocation state, not directly audible energy; they determine which voice receives the next event and must be preserved by any reset policy. |
| Scratch buffers | `resonator_input_`, `sympathetic_resonator_input_`, `noise_burst_buffer_`, `out_buffer_`, `aux_buffer_`. | Per-block input/output buffers are rewritten or cleared on relevant paths; verify all consumed ranges are initialized before use. They are not persistent resonator state by themselves. |
| Model-owned arrays | `resonator_`, `string_`, `lfo_`, `fm_voice_`, `plucker_`. | ConfigureResonators initializes only the arrays associated with the newly selected model; other model arrays can retain old state while inactive. Do not assume a model switch globally clears all DSP state. |
| Reverb | `reverb_`, only active for upstream String-and-Reverb model. | Product overlay removes this model; keep it outside the five-model product drain scope. |

### Transition and bypass observations

- `set_model()` and `set_polyphony()` set `dirty_`; the next non-bypassed
  `Process()` calls `ConfigureResonators()`. Model-specific initialization
  occurs there, not at the setter call.
- Modal configuration calls `Resonator::Init()` for active polyphony.
  String-family configuration initializes all eight Strings and LFOs and
  initializes active Pluckers. FM configuration initializes active FM voices.
- The shared excitation filters, DC blockers, note filter and limiter are
  initialized in `Part::Init()`, not in `ConfigureResonators()`. Thus a
  model switch does not itself reset these shared states.
- `Part::Process()` returns immediately when `bypass_` is true, copying
  input to both outputs and freezing all Rings DSP/control processing for
  that block. A bypassed route therefore does not drain stored DSP state.
  A disable policy that needs tails to finish must keep calling Process with
  bypass false and silence/no new events, or explicitly choose discard/reset.
- `set_polyphony()` changes the active count and seeds newly added notes;
  it does not directly reinitialize shared state. The next configuration
  initializes model-specific arrays for the new active count. State in
  previously active but now inactive voices may remain stored.
- `note_filter_` and `limiter_` are shared across all voices and models.
  They are not represented by the four current component-level probes.

### Shared-state field detail from pinned implementation

The shared components' private state is now identified precisely:

- Excitation `stmlib::Svf`: `state_1_` and `state_2_` per voice; coefficient
  fields `g_`, `r_`, `h_` change with cutoff/Q and must be treated as
  parameters rather than stored signal energy.
- `stmlib::DCBlocker`: previous input `x_`, previous output `y_`, and
  fixed pole `pole_`; only x/y are dynamic memory.
- `NoteFilter`: four-sample `previous_values_` median history,
  `note_`, `stable_note_`, delayed stable-note ring buffer,
  adaptive `coefficient_` and `stable_coefficient_`; fast/slow/lag
  coefficients are configuration.
- `Limiter`: one dynamic `peak_` envelope, initialized to 0.5 and updated
  with asymmetric attack/release slopes for each sample. Its derived gain
  changes the level of subsequent output; it is not resonator energy.

For the first shared-state fixture, separate state persistence from audible
consequence: excite one active voice, then render non-bypassed zero input.
Capture filter/DC-blocker state and limiter peak after each block. Separately
drive the limiter with a loud transient followed by silence and verify its
peak recovery. For NoteFilter, exercise a note transition and then stable
input while capturing median/lag/delay state. Do not assume every nonzero
control-state field produces a tail; classify it as event-selection,
parameter-transition or output-gain memory.

### Next host-only Part probe

Add TEST-only read-only accessors in the generated Rings tree for:
1. excitation SVF state per active voice;
2. DC-blocker previous input/output per active voice;
3. note-filter internal state;
4. limiter gain/follower state.

Then construct real Part fixtures for a transient followed by continued
zero-input rendering, and for bypass versus non-bypassed silence. Report
which shared fields persist; do not infer audible output or quiescence solely
from their magnitude. Keep model arrays and shared state separate in the
snapshot so model-switch and polyphony transitions can be tested without
collapsing ownership.

No production reset, drain, or telemetry API is proposed by this inventory.


## FM-1 regression result for FM Voice probe commit — 2026-12-18

The separate FM-1 build and regression workflow for commit
`6cee35f83a6a0d6436a6014bbb0b1b4fc52eef0a` completed successfully:

- Workflow run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50289562208
- Result: success.
- This is distinct from the pinned Rings C++ host harness, which passed the
  four drain-state probes and then failed later in the unrelated producer-owned
  sequencer owner-transition adapter compile. No producer-owned file was changed.

### Shared-state fixture refinement

The pinned source confirms that the limiter's dynamic memory is its single
`peak_` envelope; its derived gain is applied to each subsequent output sample.
The NoteFilter has distinct median history (`previous_values_[4]`), current and
stable note values, adaptive coefficients, and a delayed stable-note buffer.
These are control/transition memory, not resonator energy. A useful first
fixture must report them independently from excitation SVF and DC-blocker
signal memory. In particular, a nonzero NoteFilter or limiter snapshot must
not be counted as an audible Rings tail without a separate output-consequence
experiment.

The next implementation should remain generated-copy-only. First add and
smoke-test TEST-only read accessors for NoteFilter and Limiter alongside the
existing generated stmlib filter accessors; then add a real Part fixture for
excitation SVF/DC-blocker persistence and bypass freeze versus non-bypassed
zero-input processing. Keep each state family separately reported. No
production API, reset behavior, threshold, or target-cost claim follows from
these host observations.


## Real Part shared-state bypass/drain probe — 2026-12-18

A generated-copy-only Part fixture now exercises the actual product-configured
`rings::Part` rather than isolated DSP components.

- Host workflow run:
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50295068261
- Commit tested: `eb3fae36c14528ce62138f94a456b8c6b8ad8f0e`
- Test: `tests/rings_part_drain_shared_state_test.cc`
- TEST-only generated-copy accessors report shared excitation SVF state,
  NoteFilter state and limiter peak. No production DSP accessor was added.

Observed result:
`PASS: Part shared excitation state excited 0.0943502283, bypass froze 0.0943502283, zero-input render advanced to 0.00141296813; NoteFilter 25200.248 limiter 0.519915104`

This confirms, for the tested Modal fixture, that bypass freezes the shared
excitation-filter state exactly, while a non-bypassed zero-input block advances
and reduces that state. It does not establish a quiescence threshold or bound
future output. NoteFilter and limiter values are finite snapshots only; their
contribution to an audible-tail decision remains unproven.

The overall workflow still fails later at the existing producer-owned
`rings_seq_owner_transition.h:106` misleading-indentation warning. The
Part fixture and all five component drain probes completed successfully before
that unrelated step. The producer-owned source was not changed.

Next inventory gap: add TEST-only generated-copy observation of the shared
DCBlocker previous-input/output state and exercise it through a real String
Part fixture. Keep DC-blocker memory separate from resonator delay/filter
energy; do not combine it into a quiescence scalar yet.


## Real String Part DCBlocker bypass/drain probe — 2026-12-18

The generated-copy host overlay now exposes the shared stmlib
`DCBlocker` previous-input/output state and a Part-level sum of squares for
active voices. A real product-configured String Part fixture injects a
transient at the end of a block, then compares bypassed and non-bypassed
zero-input rendering.

- Host workflow run:
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50295627263
- Commit tested: `df64c17a6996b09d3e407a5bf6d2721fa583cb62`
- Test: `tests/rings_part_drain_shared_state_test.cc`

Observed result:
`PASS: String Part DCBlocker state excited 0.011720309, bypass froze 0.011720309, zero-input render advanced to 1.19474845e-08`

Together with the Modal Part fixture in the same run, this establishes that
both shared excitation-SVF state (Modal) and shared DCBlocker state (String)
are frozen by bypass and advanced by non-bypassed zero-input rendering in
these deterministic cases. It does not establish that either state class
alone bounds all possible future output, and the values must not be combined
into a quiescence scalar yet.

The host workflow again reached the producer-owned sequencer owner transaction
adapter test and failed at the existing
`firmware/src/rings_seq_owner_transition.h:106` misleading-indentation
warning. All component probes and the two Part shared-state tests completed
successfully before that step. No producer-owned file was changed.


## String internal state and Part model/polyphony transition inventory — 2026-12-18

Pinned-source inspection of `String` identifies additional dynamic memory beyond
the two delay lines:

- FIR damping history: `DampingFilter::x_` and `x__`.
- IIR damping SVF state and dispersion DC-blocker memory.
- Per-block interpolation history: delay, clamped position, dispersion and
  damping-compensation values.
- Low-frequency resampling phase and OUT/AUX interpolation samples.
- Dispersion-noise and curved-bridge history.
- Damping/brightness interpolation increments are transition state; target
  coefficients and user parameters are configuration, not stored resonator
  energy.

A generated-copy-only String probe now observes these fields separately from
main/stiffness delay memory and changes frequency, dispersion, brightness,
damping and position while delay energy remains. The host probe passed on
2026-12-18 (run 50309241184): main delay sumsq `2.50489537e-05`, stiffness
delay sumsq `2.58373297e-05`, and internal-state sumsq changed from
`47607.7749` to `39347.7158` after parameter changes. The values establish
finite state progression in this deterministic case, not a tail threshold.

Pinned `Part` transition inspection adds these findings:

- `set_model()` changes the model and marks `dirty_`; it does not immediately
  initialize the destination model. The next non-bypassed `Process()` calls
  `ConfigureResonators()`.
- That configuration initializes only the destination model's arrays:
  Modal initializes active resonators; String-family models initialize all
  string lines/LFOs and active Pluckers; FM initializes active FM voices.
  Arrays owned by other models are not globally cleared.
- Shared excitation SVFs, DC blockers, NoteFilter and Limiter are not reset
  by `ConfigureResonators()`. Their state therefore crosses model changes.
- `set_polyphony()` clamps the upper bound, seeds newly added notes, and marks
  configuration dirty. The next render initializes destination model state
  for the new active count. State in voices that become inactive is retained
  in storage and is not explicitly cleared by this setter.
- If bypass is set, `Process()` returns before configuration, NoteFilter,
  voices or limiter run. A pending model/polyphony transition is therefore
  deferred until the first non-bypassed block.

These are source-level lifecycle observations, not proof of audible carryover.
Next host experiment should capture old-model state, switch model, render one
non-bypassed zero-input block, and inspect both old and destination model arrays;
then repeat with polyphony reduction/increase. Keep each model's state distinct
and do not convert these observations into a quiescence threshold.


## String parameter-change probe result and FM-1 regression — 2026-12-18

- Host run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50309241184
- FM-1 regression for the same corrected source revision: pending at the time
  of this documentation update.
- String parameter-change test passed, along with Plucker, Modal, FM Voice,
  NoteFilter/Limiter, String Part DCBlocker, and Modal Part shared excitation
  probes.
- The host workflow subsequently failed at the existing producer-owned
  `rings_seq_owner_transition.h:106` misleading-indentation warning. This
  failure is independent of the completed DSP probes; no producer-owned file
  was modified.

The next experiment remains a generated-copy-only Part transition probe:
record model-owned state before and after switching model, then separately
reduce and restore polyphony to distinguish destination initialization from
retained inactive-voice storage. Do not infer audibility from stored-state
persistence alone.


## Part model and polyphony transition probe — 2026-12-19

Generated-copy-only real Part tests now cover both model switching and Modal
polyphony reduction/re-expansion.

- Test commit: `7d28e81272c5c90ae6f5f8ff819368bbdfed8ac7`
- Host run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50395915646
- FM-1 regression for that commit: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50395915683
- The host test step completed both transition fixtures successfully. The
  overall host workflow later failed at the unrelated producer-owned
  `rings_seq_owner_transition.h:106` misleading-indentation warning.

Observed model-switch result:
`PASS: Modal state 0.48529425 retained while FM configured; FM 0.209905627 -> 2.45599136; Modal post-Init block state 0.0513137671`

Observed polyphony result:
`PASS: Modal voice 1 0.451326031 retained through reduction/inactive block; expansion setter retained it, next configured block 0.0428013766`

The test verifies that reducing polyphony does not clear the now-inactive
Modal voice storage, that an inactive render leaves that storage unchanged,
and that the expansion setter itself leaves it unchanged until the next
non-bypassed Process() configures and renders the reactivated voice. The
post-block value is not a direct measurement of the exact Init() state:
the same block advances the newly initialized resonator. Likewise, the
model-switch probe demonstrates retention of the inactive Modal array while
FM is configured, but does not yet independently prove a zero-state reset
of Modal on return. No audible-tail or quiescence conclusion follows.

All instrumentation remains in an isolated generated host tree. No production
DSP state accessors, reset behavior, drain policy, threshold or telemetry
were added. The FM-1 regression result should be recorded separately once
run 50395915683 completes.


## Exact Modal Init snapshot and String-family state inventory — 2026-12-19

The generated host tree now captures Modal per-mode SVF state immediately after
`Part::ConfigureResonators()` and before the same `Process()` block renders
voices. This is a test-only seam; pinned production source remains unchanged.

Host run:
https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50396975408

Observed results:
`PASS: Modal state 0.48529425 retained while FM configured; FM 0.209905627 -> 2.45599136; Modal post-Init snapshot 0, post-block 0.0513137671`

`PASS: Modal voice 1 0.451326031 retained through reduction/inactive block; expansion setter retained it, next Init snapshot 0, post-block 0.0428013766`

For the tested Modal per-mode SVF state, this directly confirms that
`Resonator::Init()` clears the captured state on model return and on
polyphony re-expansion before rendering advances it. It does not prove that
every field in every model is reset, nor that all audible tails are bounded.

Additional source-level String-family inventory:

- Each `Part` owns six `String` instances and six cosine LFOs, regardless of
  active polyphony. String-family configuration initializes all six String
  instances and all six LFOs.
- The LFO is advanced once for each rendered string. Its value modulates the
  position/glide of sympathetic strings when the internal exciter is active.
  It is modulation phase/state, not resonator energy by itself.
- Each voice owns a Plucker with an SVF and 256-sample comb delay. Its
  `remaining_samples_` counter controls the finite noise burst; expiry does
  not itself imply the comb delay has become empty. The existing Plucker probe
  confirms counter expiry while comb-buffer energy remains nonzero.
- Sympathetic and quantized-sympathetic modes distribute strings across voices
  using `i = voice + string * polyphony`. Their string state is therefore
  per-string, not one resonator per logical voice. Changing polyphony changes
  the mapping and the number of strings rendered per voice; configuration
  currently reinitializes all String/LFO instances on the next non-bypassed
  block.
- Plucker instances are initialized only for active voices during
  String-family configuration. Inactive voice Plucker storage is not covered
  by the current Modal polyphony test.

These source observations identify the next probe targets: capture String/LFO
state across bypass and model/polyphony transitions, and inspect Plucker comb
state separately from its finite burst counter. Do not treat LFO phase,
control history, or any individual delay/filter sum as a universal audible-tail
metric.

The host workflow's DSP test step passed, but the overall run later failed at
the unrelated producer-owned `rings_seq_owner_transition.h:106`
misleading-indentation warning. FM-1 regression run
https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50396975359
was still in progress at the time of this update.



## String/LFO lifecycle host result — 2026-12-19

The generated-copy real Part lifecycle fixture now passes in the corrected
host workflow.

- Host run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50401384271
- Commit tested: `7e9f53b280a138c03cc4e0e31fa21dabb026d1dd`
- Test: `tests/rings_part_string_lfo_lifecycle_test.cc`
- TEST-only generated-copy accessors separate the six cosine LFO phase values
  from String delay/filter/control state. A post-`ConfigureResonators()`
  snapshot is captured before the same Process block advances the oscillators.

Observed result:

`PASS: String/LFO state initial 0.499999464; render 366938.828; bypass froze 366938.828; zero-input render 366940.074; inactive retained 366940.074; String re-Init snapshot 0.499999464`

This confirms for the tested String model fixture that LFO phase advances
during rendering, is frozen exactly by bypass, continues to advance during
non-bypassed zero-input rendering, remains stored while Modal is selected,
and returns to the deterministic post-initialization snapshot when String
is configured again. The aggregate String/LFO state value includes more than
phase and is not a quiescence measure. LFO phase is modulation/control state,
not resonator energy by itself.

The DSP test step passed. The overall host workflow later failed at the
existing producer-owned sequencer owner transaction adapter compile:
`firmware/src/rings_seq_owner_transition.h:106`, flagged by
`-Werror=misleading-indentation`. That source remains outside the audio
consumer scope and was not modified. No production DSP code, quiescence
metric, threshold, reset policy, or target performance claim was added.


## String main/stiffness delay lifecycle host result — 2026-12-19

The corrected generated-copy Part String/LFO lifecycle test now also checks the
six String instances' main and stiffness delay buffers independently of the
aggregate String/LFO state. The assertions passed in host run
https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50417796790
(commit `bde64c52ed52028f438c30e22893f9cdd8736214`).

The test verifies that the delay buffers are empty in the immediate
post-configuration snapshot, become nonzero after a String strum, remain
unchanged while Part is bypassed, change during non-bypassed zero-input
rendering, remain stored while Modal is selected, and are empty again in the
immediate post-String-configuration snapshot before the same block renders.
The existing LFO lifecycle assertions in the same test also passed.

This is a scoped lifecycle result for the tested String fixture and the
main/stiffness delay storage only. It does not inventory every String state
field, prove all voices/models reset identically, or establish a scalar
quiescence metric or threshold. The overall host workflow later failed at the
unrelated producer-owned `firmware/src/rings_seq_owner_transition.h:106`
`-Werror=misleading-indentation` compile. That file was not changed.


## String damping/filter reset source audit — 2026-12-19

Inspected the exact pinned `rings/dsp/string.h` and `rings/dsp/string.cc`
at eurorack revision `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`.

Confirmed dynamic state and reset behavior:

- `DampingFilter::Init()` clears both FIR history samples (`x_`, `x__`)
  and resets damping/brightness interpolation values and increments.
- `String::Init()` clears both delay lines, the FIR damping filter, the IIR
  damping SVF, dispersion-noise and bridge history, delay/position/
  dispersion/damping-compensation interpolation history, and OUT/AUX
  interpolation samples.
- `String::Init()` reinitializes the dispersion DC blocker with its fixed
  pole, which clears its previous input/output state.
- The current `String::Init()` does **not** explicitly assign
  `src_phase_`. In the normal-frequency path,
  `ProcessInternal()` sets it to `1.0f` before use. At the low-frequency
  resampling path (`src_ratio < 0.9999f`, corresponding to the sub-11.7 Hz
  corner case described in source comments), the phase is carried between
  calls and is not explicitly reset by `Init()`.

Interpretation:
- The damping FIR/IIR, dispersion DC blocker and listed interpolation samples
  are reset on String reconfiguration according to source inspection.
- `src_phase_` is a separate interpolation/control-phase field, not stored
  resonator energy. Its omission from `Init()` is a reproducibility/reset
  detail worth covering in a dedicated low-frequency fixture, but is not
  evidence of an audible residual by itself.
- No production source was changed. No quiescence metric, threshold, reset
  policy, or target performance claim is introduced by this source audit.

Next test: exercise the low-frequency `src_phase_` path across String
reconfiguration, and independently snapshot FIR history, IIR SVF state and
dispersion DC-blocker state around bypass, zero-input rendering and model
re-entry. Keep all accessors in the generated host copy.


## String damping/filter reset host result — 2026-12-19

The generated-copy String state test now verifies the reset behaviour identified
in the pinned-source audit.

- Host run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50418422170
- Test commit: `05def0e52c8cbf6d6cff2d880e942b76014b3476`
- Test: `tests/rings_string_delay_state_test.cc`
- TEST-only generated-copy accessors expose the two FIR damping history
  samples, IIR damping SVF state, dispersion DC-blocker state and
  `src_phase_`. No pinned production source was changed.

The test first excites the String state and verifies that FIR, IIR and
DC-blocker snapshots are finite and nonzero. It then establishes the
low-frequency resampling path, captures `src_phase_`, calls
`String::Init()`, and checks that the FIR, IIR and DC-blocker state are
cleared while `src_phase_` remains exactly unchanged.

The String delay-state test and this expanded damping/filter/phase test step
passed. This confirms the tested fields and fixture only; it does not prove
that every String field, model, or Part transition is covered, nor does it
establish an audible-tail bound or quiescence metric.

The overall host workflow later failed at the separate producer-owned
sequencer owner transaction adapter compile:
`firmware/src/rings_seq_owner_transition.h:106-107`, flagged by
`-Werror=misleading-indentation`. That file remains outside the audio
consumer scope and was not modified. No production reset behaviour,
quiescence threshold, telemetry, or target performance claim was added.

Next inventory work should continue with the remaining String-family
parameter/transition state and Quantized/Sympathetic String mapping. Keep
all observations in generated host copies; do not promote any individual
state sum or control phase into a quiescence decision.


## Correction: String/LFO inventory is eight slots — 2026-12-19

A re-read of the pinned `rings/dsp/part.h` and `part.cc` corrected an
earlier inventory statement: `kMaxPolyphony` is 4 and
`kNumStrings = kMaxPolyphony * 2`, so the Part owns **eight** String
instances and eight cosine LFOs, not six. `ConfigureResonators()`
initializes all eight String/LFO slots for String-family models. The
sympathetic and quantized-sympathetic render mapping is
`i = voice + string * polyphony_`; the number of strings rendered per
voice is `2 * kMaxPolyphony / polyphony_` (8, 4, or 2 for 1, 2, or 4
voices). Thus polyphony changes both the slot-to-voice mapping and the
number of strings rendered for each voice.

The generated host overlay's post-configuration LFO snapshot array was
also found to have seven entries despite the eight-slot capture loop. The
test-only array is now sized to eight, and
`tests/rings_part_string_lfo_lifecycle_test.cc` checks all eight
post-configuration snapshots against their corresponding reinitialised
snapshots. No pinned production source or DSP behaviour was changed.

- Bounds-fix commit: `96e92b650af44dbf8507da368c649e8ba9f98e63`
- Eight-slot test commit: `8211b3053121b716bece71a3b95c7b40624772cd`
- Host run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50418789620
- Verification status at this documentation update: queued.

The same source inspection confirms that sympathetic-string pitch mapping is
recomputed from current note, tonic, FM offset, structure/chord selection and
polyphony on each render. These are current control/voice-mapping inputs;
they are not stored resonator energy. The String delay/filter/LFO instances
remain the persistent per-slot DSP state. The next test result must establish
that all eight slots' LFO initialisation snapshots are covered; it does not
by itself prove every String field or every polyphony mapping is reset or
audibly equivalent.


### Eight-slot LFO frequency detail

The pinned `Part::ConfigureResonators()` LFO-frequency initializer contains
seven explicit frequencies for the eight-element `kNumStrings` array; the
eighth entry is value-initialized to zero. With the pinned approximate cosine
oscillator, zero frequency produces a fixed recurrence state
(`y0_ = y1_ = 0.5`), so slot 7's LFO output is constant rather than a
time-varying modulation. This is not a reset failure and must not be counted
as a moving phase state. The other seven configured LFOs have nonzero
frequencies.

For Sympathetic and Quantized Sympathetic models, each active voice renders
`2 * kMaxPolyphony / polyphony_` strings, and the index
`voice + string * polyphony_` distributes the work across the eight slots.
Across all active voices, the rendered indices cover all eight slots at
polyphony 1, 2 and 4. Ordinary Inharmonic String renders one String/LFO slot
per voice. A follow-up mapping fixture should check these distinct cases
without asserting that the zero-frequency eighth oscillator advances.



## String-family slot-mapping host result — 2026-12-19

The generated-copy String-family slot-mapping probe passed on the corrected
fixture.

- Host workflow: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50423368101
- Job: `string-mapping` (job ID `155580982271`), successful
- Tested commit: `8feed5d55f73f8344af8ea8ac68b6c5c31bddd28`
- Test: `tests/rings_string_slot_mapping_test.cc`
- Instrumentation: `tools/apply_rings_string_mapping_test_instrumentation.py`
  adds TEST-only per-voice render masks and per-slot frequency snapshots to
  the generated host copy. No production DSP source was modified.

Observed test output:

`PASS: String, Sympathetic and Quantized Sympathetic mappings cover all eight slots at 1/2/4 voices; per-voice masks and live pitch controls verified.`

The test confirms for its fixture that ordinary String renders one slot per
active voice, while Sympathetic and Quantized Sympathetic distribute rendering
across all eight slots at 1-, 2- and 4-voice polyphony. It also verifies
per-voice masks and changes in the rendered pitch snapshots under the tested
live controls, including Sympathetic structure/tonic/FM inputs and
Quantized-Sympathetic chord selection.

The initial retry failure was a GitHub Actions submodule checkout timeout;
the successful retry checked out the exact pinned DSP revisions and completed
the compile/run step. This successful job is specifically the host mapping
probe, not a hardware benchmark or a complete firmware release validation.

Scope limits: this confirms the tested slot indices and frequency-control
observations only. It does not prove every String state field is cleared or
retained identically, establish an audible-tail bound, provide a scalar
quiescence metric or threshold, or measure FM-1 target CPU cost. All
instrumentation remains confined to the generated host-test copy.

## Rolling delay-energy parity against real Rings String and Plucker — 2026-12-19

The generated host copy now instruments the pinned stmlib DelayLine write
operation with a TEST-only incremental energy accumulator. The independent
full-buffer sum-of-squares accessor remains the oracle. The generated-copy
Reset() also clears the accumulator whenever it clears the delay buffer.
No pinned production DSP source is modified.

Real String parity test:
- Test: `tests/rings_string_rolling_energy_test.cc`
- Host run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50448185720
- Commit tested: `011a5c18814fbe8ba7de7671752fa66c1186428c`
- Result: passed step 23. Both main and stiffness delay rolling counters
  matched independent full scans through direct writes, stiffness Allpass
  writes, dispersion enabled/disabled fixtures, wraparound, zero-input tails,
  and live parameter changes.

Real Plucker parity test:
- Test: `tests/rings_plucker_drain_state_test.cc`
- Host run: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50450786106
- Commit tested: `fcf7686b321891bfef71c748659cd564b1838c50`
- Result: passed step 21. The comb-delay rolling counter matched full scans
  during the excitation burst and for 32 additional zero-input blocks after
  `remaining_samples_` expired.

The host workflow as a whole still fails later at the unrelated
producer-owned `firmware/src/rings_seq_owner_transition.h:106-107`
`-Werror=misleading-indentation` compile. That file was not changed.

Interpretation and limits:
- The incremental update is validated against the real pinned String and
  Plucker delay write patterns exercised by these fixtures.
- This does not establish that delay-buffer energy alone detects whole-engine
  quiescence. Modal SVF state, FM Voice envelopes/feedback/follower state,
  String damping/filter state, LFO/control state, and shared Part filters/
  limiter remain distinct state classes.
- The probes do not establish a safe threshold, audible-tail bound, target
  CPU cost, or production suitability. Keep the tracker TEST-only until all
  relevant state classes and target overhead are evaluated.

## FM Voice zero-input behaviour and reset audit — 2026-12-19

Inspected the exact pinned `rings/dsp/fm_voice.h`, `fm_voice.cc`,
`follower.h`, and the Part model-configuration path at eurorack revision
`08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`.

### Dynamic state and reset behaviour

`FMVoice::Init()` explicitly resets:
- amplitude and brightness envelopes;
- carrier and modulator phase accumulators;
- gain and FM amount;
- previous carrier/modulator frequency, brightness, damping and feedback
  interpolation values;
- Follower filter state, detector values and centroid through
  `Follower::Init()`.

It does **not** explicitly assign `previous_sample_`, although
`Process()` reads it into its local feedback sample before updating it and
writes it back after processing. This is a reset/reproducibility gap in the
pinned source. It is not proof of a particular audible fault: the field's
initial value depends on object storage/lifetime and prior processing history.
Do not silently treat it as zero in a drain-state model.

The dynamic FM state includes both phase accumulators, previous-sample
feedback, the two internal envelopes, gain, FM amount, and Follower filter,
detector and centroid state. Some are oscillator/control state rather than
decaying resonator energy.

### Zero-input output is damping-dependent

With no input, Follower detector values decay according to their configured
decay coefficients, and the amplitude/brightness envelopes follow the
resulting envelope targets. However, the gain target is computed as
`1 + envelope_amount * (amplitude_envelope_ - 1)`.

For damping below 0.9, `envelope_amount` is 1, so the gain target tends
toward zero as the amplitude envelope decays. For damping at or above 0.9,
`envelope_amount = (1 - damping) * 10`; at exactly 0.9 it is 1, and
above 0.9 it is less than 1. As the amplitude envelope tends to zero, the
gain target therefore tends to a positive value for damping above 0.9.
The carrier and modulator phases continue advancing, and the oscillators
continue generating samples. Thus zero input does not universally imply
that FM Voice output will become silent.

This is an intentional operating-mode distinction to account for, not
evidence that the implementation should be changed. A future drain policy
must not classify sustained FM oscillator output as an unexpired excitation
tail without considering the model's intended behaviour and parameter state.

### Modal comparison

`Resonator::Init()` calls `Init()` on every mode SVF. Modal processing
feeds each active mode filter and sums its band-pass outputs. The tested
mode SVF state is therefore directly in the signal path; its residual
state after zero-input rendering is relevant to the Modal tail. The existing
host probe establishes persistence for its fixture, but not a complete
audible-tail bound or a safe threshold.

### Scope

This is a read-only audit of pinned upstream source. No production DSP,
generated test instrumentation, reset behaviour, quiescence metric, threshold
or drain policy was changed. The next useful host probe is to initialise an
FM Voice, explicitly seed its previously omitted `previous_sample_` only
inside a generated test copy, and compare zero-input output and state
trajectories at damping below, equal to, and above 0.9. Keep that probe
separate from any proposed production reset fix.
