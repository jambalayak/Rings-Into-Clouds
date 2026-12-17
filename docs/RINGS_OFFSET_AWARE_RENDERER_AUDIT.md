# Rings offset-aware renderer: pinned-source implementation audit

Source reviewed at the pinned upstream revision:

- eurorack: `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- nested stmlib: `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`

This is a source audit only. It does not modify the pinned submodule or connect Marbles to the audio path.

## Current verified baseline

The additive `Part::ProcessWithStrumEvents()` host overlay accepts zero, one, or two sorted T1/T2 events within its tested model/polyphony gates. Offset-zero events retain legacy equivalence for all five models. One non-zero Modal event is supported at polyphony 1, 2, and 4; two distinct Modal events are supported only at polyphony 1. Single-voice FMVoice and String (Plucker) accept one or two non-zero events through their continuous sample cursors. Sympathetic String and Quantized Sympathetic String reject non-zero events because their renderers do not yet consume the event cursor; unsupported requests are rejected before DSP state or output buffers change.

The pinned host harness now passes all five Rings models at polyphony 1, 2 and 4, including no-event and offset-zero equivalence checks. The successful run is linked from the feature branch commit history.

## Why splitting the legacy block call is not correct

A normal `Part::Process()` call is not a stateless render segment:

- `NoteFilter::Process()` advances one control sample per call and updates median, lag and delayed stable-note state.
- `Resonator::Process()` calls `ComputeFilters()` and constructs a position `ParameterInterpolator` using the supplied segment length. Repeated segment calls restart position interpolation.
- `String::ProcessInternal()` creates block-length interpolators for delay, position, dispersion and damping compensation, configures the FIR damping filter for that block length, and advances string/LFO state.
- `FMVoice::Process()` creates block-length interpolators for carrier frequency, modulator frequency, brightness and feedback.
- `Plucker::Process()` generates the full noise burst then filters the complete buffer. A trigger added by simply calling it on a later sub-block would also alter filter cadence and state progression.
- `Limiter::Process()` is recursive sample-by-sample state and must run once over the completed output block.

Therefore calling legacy `Part::Process()` on successive slices is not an acceptable implementation of sample-offset events.

## Required architecture for a real event renderer

A correct implementation needs a single block context and a continuous sample timeline:

1. Validate the complete sorted event list before any DSP state changes. The maximum count, source mask, offsets and same-sample merge policy must be explicit.
2. Configure model state once and initialise every block-wide interpolation/filter setup once.
3. Iterate the audio timeline once. At each event sample, apply the note-filter/voice-allocation transition and dispatch that event's excitation before rendering that sample.
4. Continue each resonator, string, plucker, FM envelope, oscillator, LFO, delay line and filter without resetting it at event boundaries.
5. Mix all voices and run the limiter once after the complete block.
6. Keep the old `Part::Process()` code path unchanged until the new path has equivalence and timing tests.

## First continuous resonator primitive

The host overlay now adds `Resonator::ProcessWithFrequencyEvent()` as a lower-level building block for the next Modal renderer stage. It keeps one `ParameterInterpolator` for the entire block, processes each resonator sample exactly once, and recomputes modal filter coefficients at the selected sample before processing that sample. The resonator's filter delay state is retained; the block-wide position interpolation is not restarted. Invalid offsets/frequencies are rejected before output or DSP state changes.

The new host tests check that samples before the event are identical to a legacy render at the old frequency, that the response changes after the event, that offset-zero matches a normal render configured at the new frequency, and that an out-of-range event leaves output buffers untouched.

The additive host overlay integrates the primitive into the Modal renderer. For one delayed event, the previous note's resonator frequency and excitation-filter cutoff are used up to (but not including) the event sample; both change at that sample, filter delay state is retained, and the Modal impulse is inserted there. This is tested at polyphony 1, 2, and 4. For single-voice Modal, a second distinct event inserts a second impulse at its own sample offset without restarting the block-wide resonator interpolation or filter state. Two-event polyphonic requests remain rejected. None of this is connected to firmware audio or Marbles.

## Additional block-boundary audit: note and voice state

The pinned `Part::Process()` ordering makes the polyphonic limitation more specific than just the delayed impulse:

1. `note_filter_.Process(performance_state.note, performance_state.strum)` runs once at the beginning of the block.
2. On a strum, the current `active_voice_` receives `note_filter_.stable_note()`, then the active voice rotates.
3. The newly active voice receives `note_filter_.note()`.
4. The renderer computes each voice's frequency and excitation-filter cutoff once, before rendering that voice's complete block.
5. The full input block is copied to the active voice's excitation buffer; every inactive voice receives a full block of silence.
6. Each model renderer processes the voice as a block, and the final mix is limited once.

This means moving only the impulse to an event offset is insufficient for polyphony 2/4. A real event-time transition must also change, at the same sample:

- which voice receives external input;
- which voice owns the stable note and which receives the current note;
- the active voice's frequency and excitation-filter trajectory;
- the internal excitation dispatch.

The note filter is intentionally a block-rate control process (initialised for `kSampleRate / kMaxBlockSize`). It must not be called once per event or per sub-block as a shortcut. The renderer needs to calculate its control values once per block, then schedule the resulting note/voice transition at the event sample without advancing the note filter more than once.

Likewise, resonator frequency and filter coefficients cannot simply be recalculated by calling the current block renderer on a tail segment: that would restart block-length interpolation. The required refactor is a continuous per-sample renderer (or an equivalent renderer with persistent interpolation state and in-block parameter-change points). The legacy path must remain byte-for-byte behaviourally equivalent while this new path is brought up separately.

**Implementation gate:** do not enable non-zero offsets at polyphony 2/4 until a host test proves that input ownership, note assignment, frequency change and excitation all switch at the exact event sample, while the resonator/filter states remain continuous. The current enabled scope is one non-zero event for Modal polyphony 1/2/4, plus two distinct events for single-voice Modal only.

A first host-only polyphonic Modal renderer experiment was attempted. The no-internal-exciter case passed its pre-event equivalence check, but enabling the internal exciter caused a measurable pre-event output mismatch. The experimental polyphonic renderer was therefore removed from the active overlay and polyphony 2/4 remain rejected. The mismatch must be explained and corrected before another integration attempt.

## Model-specific requirements

- **Modal:** the excitation impulse must be added to the active voice's excitation stream at the exact event sample. The current code inserts it at `resonator_input_[0]`, so an event-aware per-sample injection point is required.
- **String:** each event must trigger the selected voice's Plucker at its exact sample. Plucker noise generation and its low-pass state must remain continuous. The current full-buffer noise generation followed by one filter pass cannot simply be segmented.
- **Sympathetic String:** same event-timed Plucker trigger as String, while preserving the continuously fed sympathetic resonator input and all string delay/interpolator state.
- **Quantized Sympathetic String:** same timing constraints as Sympathetic String, while retaining its chord/quantisation note calculation.
- **FM Voice:** internal amplitude and brightness envelopes must be retriggered immediately before the event sample inside the FM voice's continuous sample loop.

## Voice and event semantics

- A T1 and T2 event at the same offset is one physical excitation with both source bits retained.
- Distinct offsets are processed in ascending sample order, with one voice-allocation transition per event.
- Polyphony 1 retriggers its sole voice. Polyphony 2/4 follow the existing active-voice rotation policy. Odd-polyphony ping-pattern behaviour must remain unchanged if ever enabled.
- A new event must update the active voice's note using the event-time stable note, without accidentally applying the same transition again at block start. The single-voice Modal hook evaluates the note filter once at block start but defers audible pitch and excitation-filter coefficient changes until the requested sample. Polyphony 2/4 remain disabled until note ownership, active-voice rotation, and input routing can all change on the same sample timeline.
- T3 is not a Rings excitation source; it remains Marbles' master clock.

## Next implementation sequence

The pure scheduler is now implemented as `firmware/src/rings_voice_event_scheduler.h` and tested independently. It validates the complete event list before mutation, applies stable/current note assignment and active-voice rotation in event order, preserves the upstream three-voice ping pattern, and retains coincident T1|T2 identity as one transition. It does not render audio, call Rings DSP, alter `Part::Process()`, or connect to the firmware audio path. A separate input-ownership timeline helper now resolves which voice receives external input at every sample, switching to the event's new active voice on the exact event sample. Host tests cover the before/at/between/at-next-event boundaries for polyphony 2 and 4. This is still a routing model, not a connected audio-buffer copy. The first sample-offset hook is implemented for single-voice Modal only. It defers resonator frequency and excitation-filter cutoff changes to the event sample while preserving filter state, and places the internal impulse at that sample. Tests verify pre-event equivalence against an old-note reference, exact impulse placement, and rejection of polyphony 2/4 without DSP-state mutation. It accepts the final legal sample and rejects `offset == size`. The legacy `Part::Process()` entry point delegates to the same internal renderer at offset zero. Other models still reject non-zero offsets.

Then implement the continuous sample-level excitation hooks one model at a time, starting with Modal (the simplest exact impulse case), followed by FM Voice and then the string family. The public event API should continue rejecting unsupported model/event combinations until that model's exact sample-offset tests pass. Only after all five models pass should the API accept general non-zero offsets and multiple distinct events.

## Required acceptance tests before enabling general offsets

- no-event output/aux equivalence with legacy processing;
- offset-zero equivalence with legacy `strum=true`;
- Modal impulse response appears at exactly the requested sample (not one sample early or late);
- two distinct events in order, each exactly once;
- coincident T1|T2 produces one excitation while preserving both source IDs;
- first and last legal sample offsets; reject `offset == size`;
- polyphony 1, 2 and 4, including voice rotation; non-zero Modal offsets must remain rejected at polyphony 2/4 until event-time voice allocation is implemented;
- no interpolation restart, filter cadence change, or delay/LFO discontinuity at event boundaries;
- bypass copies input exactly and does not mutate model state;
- run the full pinned-source host harness under deterministic RNG control.

No target firmware build, Harbor package, live Marbles connection, merge or release is part of this stage.



### Polyphonic Modal internal-exciter isolation

The polyphonic pre-event mismatch persists with the event-block external input zeroed and with the requested note held at its prior value. A host-only diagnostic that suppresses the Modal internal impulse makes the polyphonic pre-event comparison pass; the test then fails later, as expected, because the impulse-response test observes no impulse. This isolates the regression to the internal-exciter impulse path or its interaction with the delayed renderer, but does not yet establish the exact mechanism. The earlier cutoff hypothesis is not confirmed. Polyphony 2/4 delayed offsets remain rejected in the active overlay until the impulse path is isolated and a complete regression test passes.


### Polyphonic Modal impulse ownership diagnostic

A new pinned-source host diagnostic compares polyphony 2 and 4 with the internal Modal exciter enabled and disabled, using the same initial strum and deterministic RNG seed. The first strum rotates the active voice from voice 0 to voice 1. The test observes the two output groups separately: voice 0 (and voice 2 at polyphony 4) must remain unchanged, while the active voice group on the other output must show the internal impulse response. This verifies which voice group owns the impulse in the ordinary block renderer. It does not claim to reproduce the earlier delayed-event experiment or enable polyphonic offsets; those remain rejected pending a separate event-time voice-transition implementation.


### Host-only delayed polyphonic Modal reproduction

The host harness temporarily replays the historical polyphonic Modal delayed-event experiment against the pinned Rings sources. It reports the first pre-event divergence separately for the even/main and odd/aux voice groups at polyphony 2 and 4, plus whether a post-event response is observed. In Rings' polyphonic output convention these are the two mixed voice groups (even-indexed voices to main, odd-indexed voices to aux); this is not yet an individual per-voice or per-stage trace. The historical event path exists only in the host overlay script. The target firmware source and active Rings API remain unchanged, and polyphony 2/4 offsets remain disabled in production.


### Per-voice Modal host diagnostics

The host overlay captures, under `TEST` only, each voice's input ownership buffer, excitation-filter output, resonator main output and resonator aux output before mixing. The delayed-event test compares these four stages for every voice at polyphony 2 and 4, with the internal exciter both enabled and disabled. This instrumentation is absent from target builds and does not alter production firmware or enable polyphonic offsets.


### Tail-aware voice-slot lifetime policy (host-tested, not connected)

`firmware/src/rings_tail_tracker.h` now defines a small per-voice lifetime policy separate from note ownership:

- Claim marks a free slot occupied and logically held; a second claim cannot steal it.
- Note-off and release-all clear logical holds but do not clear occupancy.
- The renderer supplies a per-voice peak for each complete processed block, plus an explicit amplitude threshold and required consecutive-quiet-block count.
- A released slot becomes reusable only after the required number of consecutive blocks at or below the threshold. Any louder block resets the quiet counter.
- The policy has no hard timeout and does not stop DSP processing; this avoids an arbitrary forced cut of a long resonator tail.

The threshold and quiet-window length are intentionally caller-selected; this helper does not choose a psychoacoustic cutoff. It is a host-tested state policy only. The production renderer still needs a trustworthy per-voice output measurement and must continue processing occupied/released voices before this policy can be connected. The helper does not allocate note owners, replace the source-owner ledgers, or alter the pinned Rings DSP.
