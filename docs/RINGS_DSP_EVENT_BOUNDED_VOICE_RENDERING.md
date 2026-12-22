# Rings DSP Event-Bounded Voice Rendering Design

Date: 2026-12-18
Pinned upstream: pichenettes/eurorack
Commit: 08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4

## Purpose

Define a bounded implementation path for owner-aware note groups and sample-
accurate T1/T2 triggers without calling the complete Rings Part::Process()
multiple times per audio block.

This is a design document only. It does not modify the pinned upstream DSP or
connect the production consumer.

## Key decision: one Part call, uninterrupted model render loops

Keep one public Part::Process() call for each FM-1 audio block. Each configured
voice must advance exactly once for the full block. The event cursor is consumed
inside the model's uninterrupted sample loop; events update that lane's owner,
pitch and excitation state at the exact sample boundary.

The implementation sequence is:

1. Validate and prepare the complete ordered transaction before DSP mutation.
2. Configure the selected model once at the block boundary.
3. Clear full-block OUT/AUX accumulators once.
4. Initialise each model's block-wide interpolators and persistent loop state.
5. Render each lane for the full block, consuming its bounded events in-loop.
6. Accumulate each lane's OUT/AUX into the Part's full-block outputs.
7. Run optional reverb and limiter once, after all lanes have contributed.

Do not assume that an existing model Process() method can be called on
successive event spans. Resonator and FMVoice construct block-length
interpolators; String additionally owns source-phase/update cadence, delay,
damping, dispersion and filter history. Re-entering those methods per span can
change ramps and persistent state. A model may use a span helper only after
sample/state equivalence has been demonstrated for that exact helper.

An event at offset zero is applied before sample zero. An event at offset e
is applied immediately before processing sample e. Offset block_samples is
invalid; the last legal sample is block_samples - 1. Coincident commands are
consumed in stable transaction order before that sample is rendered.

The Part's block-level output accumulation, effects and limiter remain
single-pass. This is not repeated whole-Part processing or generic segmented
model processing.

## Upstream polyphony semantics (pinned source audit)

The upstream value is a count of persistent DSP voice lanes, not a promise
that every model behaves like a conventional independent MIDI-note allocator.
The event/owner layer must preserve the original lane behaviour while allowing
the product's note-group sources to address lanes explicitly.

Observed in the pinned `Part::Process()` / `ProcessInternal()`:

- `Init()` defaults to one lane. `set_polyphony()` clamps the requested value
  to four and seeds newly enabled lane notes from lane zero with a small
  per-lane offset. The product selector accepts 1, 2, 3 and 4.
- At each strum, the outgoing active lane receives the NoteFilter's stable
  note; the incoming active lane receives the current filtered note. For
  polyphony 2 or 4, the active lane advances round-robin. For polyphony 3,
  upstream uses the fixed ping pattern `{1, 0, 2, 1, 0, 2, 1, 0}`.
- Every configured lane is rendered on every block. Only the active lane
  receives the live external input and the active-lane trigger. Other lanes
  receive zero excitation but continue processing, which is how their
  resonator tails persist.
- With polyphony greater than one, upstream dispatches odd lanes to AUX and
  even lanes to OUT. Do not silently replace this with a mono sum if matching
  module output behaviour is required.
- Sympathetic and quantized-sympathetic modes divide the eight string objects
  among lanes: `num_strings = 2 * kMaxPolyphony / polyphony`, with string
  object index `voice + string * polyphony`. Thus polyphony changes both the
  lane count and the per-lane sympathetic-string configuration.
- Modal allocates one resonator per lane and reduces each resonator's
  resolution as polyphony rises. FM Voice allocates one FMVoice per lane.
  String-family models allocate Plucker state per lane.

Implication for the event renderer: a four-lane implementation must retain
four continuously advancing model states, lane-specific pitch/trigger state,
the original 3-lane ping-pong order, and the OUT/AUX lane routing. A source-
aware owner allocator may sit above these lanes, but it must not redefine
upstream's polyphony setting or reset/reconfigure the DSP lanes on note events.
The source's complete NOTE_ON/OFF groups are an additional product capability;
they are not evidence that stock Eurorack Part already implements arbitrary
independent MIDI chord ownership.

## Per-voice state

Each of the four DSP voices needs persistent state independent of the currently
active note owner:

- Current pitch and any pitch-transition/glide state.
- Owner identity and held/released status, separate from resonator occupancy.
- Per-voice note smoothing/filter state; do not reuse the single Part-wide
  NoteFilter as if it could independently smooth four simultaneous pitches.
- Per-voice excitation input scratch.
- Per-voice sympathetic excitation scratch for string models.
- Per-voice noise-burst scratch for Plucker processing.
- Per-voice event cursor / next-event position, or an equivalent bounded
  iterator position.
- Tail occupancy and quiet-block tracking, with release not equated to silence.

The existing resonator, string, FMVoice, excitation filter, DC blocker and
Plucker objects are already indexed by voice. Their event-driving state must
follow the same voice index.

## Scratch memory

The pinned Part starts with three shared 24-sample float work arrays:
resonator input, sympathetic feedback input and Plucker noise (288 bytes
total). The project scratch overlay now separates the persistent sympathetic
feedback state by lane:

- resonator input: one reusable 24-float work array (96 bytes)
- sympathetic feedback: 4 x 24 floats (384 bytes), one persistent buffer per
  lane so string-zero feedback cannot cross into another note's strings
- Plucker noise: one reusable 24-float work array (96 bytes)
- total: 576 bytes, +288 bytes over the pinned shared-scratch baseline.

The resonator-input and Plucker-noise arrays remain shared temporary work
buffers because Part renders lanes serially; neither stores cross-lane DSP
history. The String, Plucker, filter and resonator objects themselves remain
lane-indexed. OUT/AUX accumulation buffers also remain shared and block-scoped.
Do not allocate scratch on the audio stack. Verify target RAM and stack maps
after the complete renderer is implemented.

## Uninterrupted event-loop execution details

### Input and excitation

For each voice, prepare that lane's excitation input from the appropriate
source for the full block, applying source/owner changes at their event samples. Do not copy external input only to active_voice_; that
would leave other held voices without their own input history.

Run the voice's excitation filter in the uninterrupted block loop, preserving
its filter state across events and blocks. For internal excitation, add only the trigger
impulse/noise belonging to that voice.

The current code inserts the Modal pulse at scratch index zero. The owner-aware
loop must add it only to the addressed lane at the event sample; never restart
the pulse at an artificial processing-span boundary.

### Modal voice

At the strum event boundary, add the pulse to the triggering voice's input at
that sample. Continue the resonator's existing loop and interpolation state
through the remainder of the block.
Other held voices continue resonating and are rendered for the same number of
samples; they are not silenced just because they are not the newest voice.

### FM voice

Call TriggerInternalEnvelope() for the addressed voice at the event boundary
inside the FMVoice sample loop. Continue the same block-wide interpolation and
phase/feedback/envelope state without retriggering other voices.

### Plucked/string voice

Call Plucker::Trigger() for the addressed voice at the event boundary inside
its uninterrupted render loop. Use voice-local noise scratch so one voice
cannot overwrite another voice's burst.

For sympathetic string models, keep the string-slot mapping
voice + string * polyphony_. The within-note coupling signal generated from
string zero must be written to that voice's sympathetic scratch only. It must
not become excitation for another note voice. Continue advancing every string
object assigned to that voice for every sample, including released voices
whose resonators are still ringing.

### Pitch changes and filter parameters

Apply owner pitch updates at their exact event boundaries. A new note group
may address multiple voices at the same offset; all pitch/owner updates must
be committed before rendering the first sample after that offset.

Do not change polyphony to allocate note groups during playback. Upstream
ConfigureResonators() reinitializes model objects when model/polyphony changes,
which would destroy active tails.

The current excitation-filter cutoff uses active_voice_ to distinguish the
active voice from all others. Replace that binary condition with per-voice
held/trigger/tail policy. A released voice may need a different cutoff policy,
but it must continue advancing and must not be reset or abruptly muted.

## Event ordering and allocation

Consume the already validated transaction cursor in stable sample order.
At one sample offset:

1. Apply block-start or timed release actions in transaction-defined order.
2. Apply note-owner OFF / release transitions.
3. Apply note-owner ON / retrigger transitions.
4. Apply T1/T2 strum events, retaining source identity.
5. Continue the uninterrupted model loop at that sample.

The final ordering must match the transaction contract and be fixed by tests.
For a same-offset chord, allocate/claim the complete pitch group before
rendering that sample. Do not turn one chord group into several whole-Part
Process() calls or restart a model's block interpolators at event boundaries.

A voice slot can be reassigned only when it is genuinely free. Logical note-off
releases ownership but does not erase the resonator tail. Tail tracking must
not impose a hard timeout or force-cut a still-audible resonator.

If there are not enough free voice slots for a new group, apply an explicit,
tested policy (reject the complete group or a documented voice-steal policy).
Never partially allocate a chord.

## Bounded iteration and real-time constraints

- Maximum voices: 4.
- Maximum block samples: 24.
- Maximum transaction events: bounded by the existing transaction capacities.
- No heap allocation.
- No full transaction copy on the audio stack.
- No recursion or unbounded event search.
- Use one cursor per voice or one shared transaction cursor with a bounded
  pending-action fan-out; prove each action is consumed exactly once.
- A per-voice scan of the bounded event list is simple but multiplies event
  visits by at most four. Measure target cost before choosing it.
- Every voice advances exactly block_samples samples per Part call, whether
  held, released, or tailing.
- Events are consumed in the uninterrupted sample loop; coincident actions
  are all applied before the affected sample is rendered.
- Reject malformed offsets and invalid group ownership before rendering begins.

## Required tests before production connection

### Event and span boundaries

- No events: every voice advances exactly the full block.
- Event at offset zero.
- Event at offset one.
- Adjacent events at different offsets.
- Multiple events at the same offset.
- Event at the last legal sample.
- Reject offset equal to block_samples.
- Several events at one offset are consumed in stable order without restarting
  or segmenting a model render call.
- Every event is consumed exactly once.

### Chord ownership

- Four-note group starts all four notes on the same sample.
- OFF uses the saved owner/pitch snapshot after current controls change.
- Retrigger preserves owner identity.
- Slide/tie/ratchet semantics preserve legacy sequencer behaviour.
- A failed group allocation does not start only part of the chord.
- Released resonators retain tails and cannot be reused until the chosen quiet
  criterion is satisfied.

### Model-specific trigger behavior

- Modal pulse occurs at the event sample, not segment start or block start.
- FM envelope triggers at the event sample.
- Plucker trigger/noise begins at the event sample.
- T1 and T2 at different offsets remain distinct.
- Simultaneous T1/T2 preserve the combined source mask and defined semantics.
- Per-voice sympathetic feedback never crosses into another note voice.

### Audio continuity and target cost

- Compare no-event output against the existing single-span renderer.
- Compare offset-zero events against the legacy path where semantics match.
- Check continuity across arbitrary segment boundaries for every model.
- Verify OUT/AUX accumulation and limiter/reverb are unchanged at block scope.
- Measure CPU1 cycles, worst-case event density and stack high-water mark.
- Measure target RAM, including the +288-byte scratch increase and all new
  owner/pitch/cursor state.

## Explicit non-goals

- Do not call Part::Process() once per note in a chord.
- Do not render one-sample whole-Part blocks to fake sample accuracy.
- Do not use active_voice_ as the owner/trigger state for all voices.
- Do not share sympathetic or noise scratch between note voices.
- Do not reset model objects or change polyphony to make room for a chord.
- Do not connect the production consumer while sequencer, ARP and Marbles
  producer call sites remain incomplete.

## Readiness

This is a concrete implementation design, not proof that event-aware loops
are implemented. Preserve each helper's block-size assumptions and
interpolation setup (including SVF, String, Resonator, FMVoice, Plucker and
NoteFilter). Add no-event sample/state equivalence tests, event-boundary tests
and target measurements. The full Part-level reverb and limiter must remain
single-pass.

## Current implementation boundary audit (2026-12-21)

The pinned-source review confirms that the existing event work is still a set of
bounded primitives and partial model overlays, not a connected owner-aware
four-lane renderer:

- `rings_event_consumer.h` converts validated transaction actions into
  per-voice commands and commits allocator/cursor state atomically. It does
  not call Rings DSP methods or own DSP lane state.
- The Part strum-event overlay adds sample-positioned strum handling. The
  Modal timeline overlay can build per-lane pitch-frequency events for
  Resonators. This is useful groundwork, but its timeline is derived from the
  Part's strum/NoteFilter path; it is not yet driven by arbitrary
  `VoiceCommand` NOTE_ON/OFF ownership transitions.
- FMVoice has sample-positioned trigger and pitch helper APIs. Plucker has a
  sample-positioned trigger helper. These APIs do not by themselves provide
  independent note ownership, lane-local excitation routing, or a complete
  Part-level dispatch path.
- In the pinned Part renderer, `active_voice_` still selects the only lane
  receiving the external input and the only lane receiving the normal
  internal-exciter strum. The other configured lanes render zero excitation
  so their existing tails continue. That stock behaviour must remain the
  no-event compatibility path, but it cannot represent four independently
  held owner voices without the planned lane-local event/input layer.

### Integration gate

Do not describe the audio consumer as integrated until all of these are true:

1. Every accepted NOTE_ON/OFF/RETRIGGER command is dispatched to the
   addressed persistent DSP lane at its original sample offset.
2. Each lane has independent pitch/owner/release state and excitation scratch;
   a note-off releases ownership without clearing that lane's DSP tail.
3. All configured lanes render exactly one block of samples per Part call,
   including lanes with no event in that block.
4. Modal, Sympathetic String, String, FM Voice, and Quantized Sympathetic
   String each have model-correct lane trigger and pitch handling.
5. Existing stock polyphony 1/2/3/4 lane setup, the three-lane ping pattern,
   sympathetic string-slot mapping, and odd/even OUT/AUX routing remain
   covered by regression tests.
6. No-event rendering remains equivalent to the pinned upstream path, and
   offset events pass boundary, continuity, target-cost, RAM, and stack tests.

The next implementation unit should therefore be a bounded Part-level
per-lane command dispatcher and lane-local render state, introduced first
behind host tests. It should consume the existing `VoiceCommand` stream
without calling `Part::Process()` recursively or changing polyphony during
playback. The five model renderers can then adopt that common dispatch
contract while retaining their distinct excitation algorithms.


## Pinned DSP block-interpolator audit (2026-12-21)

A source-level check at the pinned upstream commit confirms that a naive per-event call to the existing model `Process()` methods is not a safe way to implement sample-accurate lane events:

- `Part::Process()` performs its note-filter update once per block, then iterates all configured voices. It owns one shared `resonator_input_`, `sympathetic_resonator_input_`, `noise_burst_buffer_`, `out_buffer_`, and `aux_buffer_`; the shared scratch is overwritten serially for each voice. Independent owner voices therefore need lane-local excitation and feedback scratch, not merely a command-to-lane lookup.
- `Resonator::Process()` constructs `ParameterInterpolator position(&previous_position_, position_, size)` for the supplied call. Splitting one block into several calls changes the interpolator's ramp length and updates its previous-value state at each segment boundary. A correct event path must preserve a single block-wide parameter trajectory while allowing frequency changes at exact event samples.
- `FMVoice::Process()` constructs block-length interpolators for carrier increment, modulator increment, brightness, and feedback. It also derives the modulator frequency from the carrier frequency at call entry. Calling it once per event segment changes those ramps and can change FM ratio behaviour. The existing FM pitch-event overlay is the relevant pattern: keep one uninterrupted sample loop and retarget the active ramp at the event sample, preserving phase, feedback and envelope state.
- `String::Process()` delegates to `ProcessInternal<true/false>()`; it is not a stateless span wrapper. Its internal delay and parameter state must be inspected and given an event-aware full-block loop before any segmented-call strategy is accepted.
- The Part-level output accumulation, optional reverb path and limiter are block-scoped. They must remain single-pass after all lane renders, with the product-only configuration continuing to exclude the retired String-and-Reverb model while retaining the separate product reverb effect.

### Renderer implementation consequence

The next implementation should not be a generic loop that calls each existing `Process()` method on `[begin,end)` spans. It must introduce event-aware per-model sample loops (or equivalent cursors) that initialise block interpolators once, consume bounded lane events inside the uninterrupted loop, and preserve the no-event path exactly. Modal frequency events, FM pitch/trigger events, Plucker trigger events, and String delay/dispersion/damping events need separate model-specific treatment. The String and sympathetic-string path is the largest unresolved risk because each lane owns multiple coupled String instances and per-lane feedback scratch.

This audit is a design constraint, not a claim that the full renderer is implemented. The production consumer remains disconnected until all five model paths have event-aware tests, no-event equivalence, offset-boundary continuity, and target RAM/CPU/stack measurements.

## String full-block loop audit refinement (2026-12-22)

The pinned `String::ProcessInternal()` review identifies additional state that
must be handled explicitly by any future in-loop frequency-event implementation:

- `src_ratio` is derived once from the block-entry `frequency_` and clamped
  delay. In the normal operating range, the code also forces `src_phase_ = 1`
  and `src_ratio = 1`. At very low frequencies, the ratio controls how often
  the delay-line/filter update runs. A pitch event therefore cannot be treated
  as only a new delay target: it also changes the source/update cadence. The
  event path must define how the ratio changes while preserving phase and
  avoiding an unintended skipped or duplicated delay-line update.
- The IIR damping filter coefficients are configured once at block entry from
  the current frequency, damping and brightness-derived cutoff. Changing
  frequency mid-block changes that target too. Reconfiguring the filter at an
  event may itself alter its response; the implementation must preserve filter
  state and specify a bounded coefficient transition rather than silently
  resetting the filter.
- The FIR damping coefficient/brightness ramp and damping-compensation target
  are also derived at block entry. A frequency event must retarget these from
  their current in-block values over a defined remaining trajectory. It must
  not restart the original full-block ramp or jump to the new target.
- Dispersion noise filtering uses a block-entry `noise_filter` derived from
  brightness. Dispersion's own interpolator advances only when the source
  phase crosses its update boundary. An event-aware path must preserve this
  cadence and the random-number consumption order for the no-event path.
- The output/auxiliary crossfade history (`out_sample_`, `aux_sample_`) and
  `src_phase_` are persistent state. They must continue across the event
  without clearing or reinitializing either pair.

Consequently, the safe implementation is not merely to add an event callback
that changes `frequency_` inside the existing loop. It needs a clearly
specified per-sample or per-source-update retarget policy for delay, update
ratio, damping and dispersion-derived targets, with persistent interpolation
state. The no-event branch must retain the existing arithmetic and random
consumption order exactly. Tests must include frequencies on both sides of the
low-frequency upsampling threshold, in addition to ordinary musical pitches,
and must compare the complete String state as well as rendered samples.

### String event-loop acceptance criteria

The frequency-event implementation must explicitly choose and test these
policies before it is considered complete:

1. **Update cadence:** recompute the clamped delay and source ratio from the
   new frequency at the event sample. Preserve the fractional source phase
   across the transition; retain the upstream normal-range rule that pins the
   phase to one and uses a ratio of one. Do not reset the phase merely because
   a new note arrived.
2. **Delay/position ramps:** retarget from the current interpolator values,
   not from the previous block's stored values. The event's ramp denominator
   must be based on the remaining output samples while retaining the original
   source-update cadence. This needs a cursor that can expose its current
   value and change its target without invoking a destructor or restarting the
   full-block interpolation.
3. **Damping:** retain FIR history and its current coefficient values. Retarget
   coefficient increments from the current values. For the IIR path, preserve
   the filter's delay elements and define a bounded coefficient transition;
   calling the existing coefficient setter at an event is not accepted as
   proof of click-free continuity.
4. **Dispersion:** retain dispersion interpolation, noise-filter state,
   allpass/stretch delay state and curved-bridge/DC-blocker state. A pitch
   event must not consume extra random values or skip an update that the
   no-event path would have performed.
5. **Block boundary:** after the event-aware loop, the next block must begin
   from the exact persistent values left by the loop. The no-event call must
   still execute the original code path and remain sample/state equivalent.

The event implementation should initially be restricted to frequency changes;
patch-parameter events for brightness, damping, position and dispersion should
not be smuggled into the same change without their own target-transition
contract. Acceptance tests must compare samples and observable persistent
state for no-event, offset-zero, mid-block and final-sample cases, including
transitions into and out of the low-frequency source-ratio regime.
