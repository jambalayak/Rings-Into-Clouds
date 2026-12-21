# Rings live audio integration gate

Status: design audit only. The pinned Rings DSP, C ABI, sample-rate bridge and
sample-positioned T1/T2 event path have host coverage, but none is connected to
the production FM-1 audio renderer yet. Do not expose engine ID 15 or claim
Harbour/hardware playback until the gates below are implemented and tested.

## Confirmed production seams

- `fx.c::mix_part()` obtains one mono part buffer, calls `track_render()`,
  then applies the ordinary mono insert/mute/level/pan path into stereo mix.
- The stereo Rings branch must be selected **before** `track_render()` and
  before the `nr == 0` / tail early-return logic. Rings has no legacy voice
  objects, so placing its renderer after `track_render()` would either never
  call it or would incorrectly depend on legacy voice activity to keep its
  resonator tail alive. The Rings branch must finish its own tail/meter and
  modulation bookkeeping, then return without touching the mono scratch,
  DIST, INSERT, SPREAD or legacy mono pan loop.
- The audio ISR invokes `mix_block()` in `CTL`-sized chunks while filling each
  128-frame DMA half. A production bridge must use the actual `CTL` value and
  persistent stream state across those calls; it must not assume that one DMA
  half, one Rings block, and one Clouds block are interchangeable. Rings Part
  calls remain capped at 24 frames and Clouds calls at 32 frames.
- `voice.c::track_render()` calls the engine's optional `post(t, out, n)`
  after its voices, including when no voice is active.
- The `engine_t::post` contract is mono: it receives one `int32_t *out`
  and returns 1 while its tail sounds. It cannot preserve Rings' independent
  OUT and AUX outputs.
- Rings' C ABI owns exactly one static `rings::Part` and one Strummer. This
  matches the product decision to ship one Rings instrument, not two.
- `rings_stream_bridge.h` already keeps independent OUT/AUX streams through
  the rate converter, but its result is not consumed by the production mixer.
- The bridge's current event input is deliberately narrower than the validated
  block transaction: it accepts only T1/T2 strum source masks. It does not
  consume note groups, RELEASE-ALL, or MIDI owner-release masks. Its Strummer
  state is processed once for the whole converted block, and the same
  `ric_rings_performance_t` snapshot is then used for every Part chunk. Passing
  only the transaction's strum lane would silently drop pitch/gate changes;
  treating a note group as a strum would be musically wrong.
- The next event-consumer layer must merge the transaction in sample order,
  translate note-group ownership into the Rings pitch/performance state, and
  split Part processing at every note/performance boundary as well as T1/T2
  boundaries. RELEASE-ALL and MIDI release masks must clear only their owned
  input pitches, not reset the Part/Strummer or truncate the resonator tail.
  Equal-offset ordering remains keyboard, MIDI FIFO (including ordered bulk
  releases), sequencer, ARP, then T1/T2. The existing transaction cursor
  already supplies this order; the missing piece is the stateful Rings-side
  note-owner/pitch reducer and its DSP-call adapter.
- The transaction's note-source enum contains MIDI, keyboard, sequencer and
  ARP only. Drum lane hits are excluded by the sequencer adapter before
  publication; they must continue to the independent Track 2 drum renderer
  and must never be converted into Rings note groups.
- `fm1_main()` currently calls only `ric_dsp_link_anchor()` for link
  retention. DSP construction/initialisation is intentionally absent.
- `tools/build.py` adds the Rings/Clouds C++ objects only for
  `FELUCCA_RIC=1`, the diagnostic link switch. The ordinary runtime switch
  does not link those objects.

## Integration decisions

1. Keep engine ID 15 reserved and hidden until the production renderer,
   boot lifecycle, note handling, UI, project validation and target tests land
   together. Do not map it to ANALOG or another legacy engine.
2. Do not use `engine_t::post` as the final Rings renderer: its mono contract
   would collapse OUT/AUX. Add a Rings-specific stereo render seam in
   `mix_part()` (or a carefully designed stereo engine hook) so OUT and AUX
   reach the left/right mix independently before the common master path.
3. Keep one global Rings Part/Strummer, with one persistent stream bridge and
   one performance/patch state. Do not instantiate one per live part.
4. Construct and initialise DSP during boot, after RAM clearing and before
   audio/CPU2 starts. Never construct, initialise, allocate or change model
   from the audio interrupt. Define a separate production-link build switch;
   do not overload the diagnostic `FELUCCA_RIC` meaning.
5. The live Rings note path must translate note-on into Rings pitch plus a
   sample-positioned strum, and handle note-off/retrigger/tail semantics
   without depending on the legacy per-voice renderer to make the sound.
6. The bridge's OUT/AUX, event scheduler and DSP state must be safe under both
   one-core and CPU2 rendering. UI writes to model/patch/performance state need
   a coherent block-boundary handoff.
7. Keep Drums on legacy project Track 4 (project index 3) and Rings on legacy
   project Track 1 (project index 0). Preserve serialized four-track project
   layout; the two live slots are a runtime mapping only.

8. First-pass stereo mix policy: Rings OUT feeds the left mix and Rings AUX
   feeds the right mix as independent channels. Apply the part LEVEL to both,
   apply MUTE/performance mute to both, and interpret PAN as stereo balance
   (attenuate the opposite side; do not collapse or cross-sum the channels).
   Bypass the legacy mono DIST and INSERT stages for Rings in this first route.
   Revisit effects only after a stereo-aware implementation has its own tests.

## Required verification before enabling ID 15

- Host test the stereo mix seam with independent OUT/AUX signals, the initial
  DIST/INSERT bypass policy, stereo-balance PAN, shared LEVEL/MUTE, and the
  ordinary Drums path.
- Test note-on, note-off, retrigger, overlapping notes, all five Rings models,
  and natural resonator tail completion.
- Test one-core and CPU2 ownership/ordering; prove the Rings processor is
  never entered concurrently.
- Compile/link the actual production C++ objects under a distinct runtime
  build flag, then inspect target RAM/POOL and audio-cycle budgets.
- Run the existing host DSP/ABI/stream tests and project/engine regression
  tests; add all touched paths to the appropriate CI filters.
- Only after those checks: register the Rings descriptor, add ID 15 to
  `ENGINE_ORDER`, set the Rings default on the mapped project track, and
  permit ID 15 in project validation.

The existing diagnostic link map, host bridge tests and Harbour raw-tick
benchmarks are not proof of live FM-1 audio playback or target CPU performance.

## CPU2 ownership finding (source audit)

The runtime mapping is explicit in `core.h`: live index 0 is Rings (project
Track 1), and live index 1 is Drums (project Track 4). The current source now
filters candidate masks through `live_cpu2_part_mask()`, which removes the
Rings bit and retains only the Drums bit. The CPU2 entry point applies the same
filter defensively before calling `mix_part()`. Thus the single global Rings
Part/Strummer/stream bridge is reserved for CPU1, while Drums may still be
assigned to CPU2.

A regression was added to `tests/live_part_mapping_test.c` and the active
pinned-Rings host workflow. It checks Rings-only, Drums-only, combined,
out-of-range masks, the legacy four-part build, and the two-part runtime with
CPU2 enabled and disabled. This protects the ownership boundary; it does not
yet connect the Rings renderer to `mix_part()` or prove concurrent audio
processing on the target.

Boot order is also now confirmed in source: `felucca_init()` runs first,
then optional `fm1_cpu1_start()`, then `audio_init()`. The Rings construction
and initialisation hook therefore belongs after general firmware initialisation
but before the CPU2 start and audio bring-up, unless a separate documented
quiescent-init barrier is introduced. The current `ric_dsp_link_anchor()`
call occurs earlier and is link retention only; it is not DSP initialisation.

The existing mono `mix_part()` effects path is not automatically suitable for
Rings OUT/AUX. The integration must specify whether DIST/INSERT/performance
mute are bypassed, applied independently, or receive a deliberately derived
mono signal, while preserving the two outputs until the stereo mix. That policy
must be tested with independent OUT/AUX test signals before enabling ID 15.

## Validated float-to-stereo hand-off (host tested)

The project now has a separate C helper, `rings_stereo_render.h`, which
converts Rings float OUT and AUX independently using the provisional native
FM-1 voice scale (24,000 integer units per float unit), then applies the
existing part LEVEL/MUTE/PAN law through `rings_stereo_mix.h`.

The helper converts the complete block into caller-owned scratch buffers
before touching the stereo accumulators. A non-finite or overflowing sample
rejects the block without partially changing the mix. The host test covers
signed samples, representative measured levels, independent channel routing,
muting, and rejection atomicity. Pinned Rings host workflow #265 passed all
31 steps.

This is a tested hand-off primitive, not yet called by `mix_part()`. It does
not implement Rings note ownership, note-off/tail handling, Marbles event
handoff, production C++ linking, or boot-time DSP initialisation. Keep engine
ID 15 hidden until those gates and the full production audio-path tests pass.

## Note lifecycle audit (source-confirmed blockers)

The current note path is not yet suitable for a sample-accurate Rings takeover:

- `events_block()` computes an FM-1 sample offset for MIDI packets in the
  runtime build, but its note dispatch still calls `midi_event(st, ch, d1, d2)`;
  the offset is not passed into the note-on/off path. The downstream
  `trk_note_on()` / `trk_note_off()` interfaces also have no event-offset
  argument. A Rings route cannot recover the original MIDI timing after this
  information is discarded.
- Keyboard, arp, chord, sequencer and MIDI note sources converge on
  `trk_note_on()` / `trk_note_off()`. A takeover must preserve those source
  semantics rather than intercepting only USB-MIDI.
- `track_render()` always selects `ENGINES[t->engine]` and renders the legacy
  per-voice array before its optional mono `post` hook. Rings must have an
  explicit branch that prevents legacy voices from rendering for engine ID 15;
  placing Rings in `post` would still violate the separate OUT/AUX requirement.
- The existing C ABI event function carries sample-positioned T1/T2 strums,
  while the voice-event scheduler is currently a host-tested planning layer.
  There is not yet a production ABI event for a pitch change at a sample offset.

Integration rule: carry an explicit sample offset through the common note
source dispatch (MIDI, keyboard, arp/chord and sequencer) into a bounded,
block-local Rings event batch. Validate and sort/coalesce that batch before
DSP state changes. At each note-on, update the pitch and issue the appropriate
strum at that sample. A note-off releases the *input ownership*; it must not
hard-reset or reconstruct the resonator. Let Rings' resonant energy decay
naturally, and keep processing until its output tail is genuinely silent.
Retriggers and overlapping notes must use the existing tested voice timeline
rules, not a second Rings instance.

This audit is intentionally a design checkpoint: no production note routing
has been changed. The next code change should introduce the explicit event
offset through the shared note-dispatch API and unit-test all note sources
before the Rings renderer is attached.

## Latest firmware CI status

The firmware workflow associated with the stereo hand-off change was
cancelled during the AC79 SDK installation step. The target ABI compile,
production DSP compile and firmware build steps were skipped, so this run is
not a firmware build pass. The Rings host workflow completed all 31 steps
successfully. Re-run the firmware workflow after the next source change and
confirm the SDK fetch step completes before relying on target results.

## Expanded note-source timing audit (14 December 2026)

The source audit now distinguishes the timing information available at each
input source:

- USB/TRS MIDI: `events_block()` calculates `event_offset` from the captured
  FM-1 timer ticks, but `midi_event()` currently accepts only status, channel,
  data 1 and data 2. The offset is discarded before `midi_note_event()`,
  `midi_play()`, and the common `input_on()` / `input_off()` dispatch.
- Front-panel keyboard: `keyboard_block()` resolves key transitions inside
  the audio block, then `key_on()` / `key_off()` call the same input dispatch.
  There is currently no sample index associated with a key transition in this
  note path. Treating every key as offset zero would be an explicit timing
  policy, not a measured event position.
- Sequencer: `seq_tick()` increments `seq_pos` by the block advance and may
  cross one or more step boundaries. NUDGE/TIME and ratchets can trigger
  additional notes inside the block. The current `seq_step()` and
  `trk_note_on/off()` calls receive no sample offset. The correct offset must
  be derived from the pre-block phase plus the exact boundary/nudge/ratchet
  threshold, not guessed from the final `seq_pos`.
- Arpeggiator: internal and external clock paths can fire notes or release
  them during `arp_step()`. The external-clock grid has a distinct advance
  from the audio block length, so the event's sample position must be carried
  through the grid crossing calculation rather than defaulted to zero.
- Chord expansion: MIDI and keyboard chords fan one input into multiple notes.
  All notes generated by one chord press must retain the same source offset;
  their ordering must be deterministic.

The common dispatch boundary is `input_on()` / `input_off()` for keyboard and
MIDI, but sequencer and arpeggiator events currently call `trk_note_on/off()`
directly. The safe integration therefore needs one bounded note-event staging
API used by both paths, with source identity, note-on/off kind, note, velocity,
and sample offset. The block builder must reject out-of-range offsets and
capacity overflow before publishing any events; stable sorting must preserve
same-sample ordering for retriggers and chord members. MIDI events use their
captured timer-derived offsets. Keyboard transitions need a measured scan-to-
block offset. Sequencer and arp must calculate offsets at the point their
phase/grid crossing is detected.

No production note-dispatch code was changed in this audit. This is deliberate:
adding an offset parameter only to MIDI would create a misleading partial
claim while keyboard, sequencer, arp, note releases and chord fan-out still
lose timing. The next implementation should land the shared bounded event
batch plus source-specific offset propagation and host tests as one unit.

## Bounded note-event batch primitive (host CI pending)

Added `firmware/src/rings_note_event_batch.h` as a C11-compatible, fixed-size
block-local staging primitive. It carries sample offset, note-on/off kind,
source (MIDI, keyboard, sequencer, arpeggiator), note and velocity. Events are
stably inserted by sample offset, retaining call order for same-sample chord
members and retriggers. Chord fan-out can be appended atomically; invalid data
or capacity exhaustion cannot partially publish the chord. Capacity is 16
note events per audio block, with an explicit overflow flag.

Added `tests/rings_note_event_batch_test.c` and wired it into the pinned Rings
host workflow and path filters. The helper is not yet called by
`midi_event()`, `input_on/off()`, `seq_step()` or `arp_step()`; therefore it is
only the shared staging primitive, not proof that live note-source timing is
preserved. The next change must connect every source adapter and test the
source-specific offset calculations before this batch is consumed by Rings.

## First live-source staging adapter (14 December 2026)

The block-local batch is now owned by `seq.c` as the exported CPU1 symbol
`ric_rings_note_events` and is reset at the start of each `events_block(n)`.
The MIDI path now carries the timer-derived `event_offset` all the way through
`midi_event()`, `midi_note_event()`, chord expansion, note ownership release,
pedal-up, CC120/121/123 handling, and `input_on/off()`. A repeated MIDI note
therefore stages its old note-off before its new note-on at the same sample.
MIDI route reconciliation releases are staged at block offset zero because
those releases are generated at the block boundary, not by a timestamped MIDI
packet.

Keyboard key-on/off also enters the batch through the common input adapter,
with an explicit offset of zero. This is deliberately a coarse block-boundary
placeholder: the keyboard scan timestamp is not yet translated into a sample
position. Do not describe keyboard events as sample-accurate until the scan-to-
DAC timing is measured and the offset is calculated.

This is still a staging-only sidecar. Existing `trk_note_on/off()` calls remain
unchanged, so current legacy audio behavior is not replaced and Rings does not
yet consume the batch. Sequencer and arpeggiator still call `trk_note_on/off()
directly and are not staged. Their offsets must be calculated from exact step,
NUDGE, ratchet, arp-grid and release boundaries before the Rings renderer is
allowed to consume events. The batch overflow flag is available for the future
consumer to treat a truncated block as invalid; no silent partial Rings block
may be rendered.


## Sequencer phase-to-sample timing audit (14 December 2026)

A direct read of `seq_tick()`, `seq_play()`, `seq_nd_due()`,
`seq_nd_start()`, `seq_ratchet()` and `seq_step()` confirms that
sequencer note generation is not yet connected to the Rings event batch.

The important timing detail is that `seq_tick(t, n)` first advances
`t->seq_pos` by the whole block's clock advance, then loops over every
crossed step boundary. The same pass can also fire a pending late NUDGE/TIME
event, an early NUDGE event, and one or more ratchet repeats. The note calls
inside `seq_step()` have no sample-offset parameter. Simply using the final
`seq_pos`, or assigning every event offset zero, would place these notes at
the wrong point in the block.

For the internal clock, a future implementation can retain the pre-block
phase and calculate the elapsed sample distance to each threshold crossing.
The block offset is the corresponding elapsed distance from the start of the
block. This must be calculated separately for:
- the first step at PLAY/restart (the sentinel phase used by `seq_start()`);
- each ordinary step boundary, including multiple boundaries in one block;
- a step's late NUDGE/TIME threshold;
- the following step's early NUDGE threshold;
- each ratchet subdivision threshold; and
- note releases when the sequencer gate expires.

External clock mode is not interchangeable with the internal calculation:
`seq_tick()` first transforms `n` through `midi_grid_advance()`, so its
phase advance is in sequencer-grid units rather than a direct count of audio
samples. A correct external-clock event offset needs the grid's pulse-to-audio
sample mapping (or an equivalent timestamp carried from accepted clock
pulses). Do not apply the internal formula to this transformed advance.

The implementation should pass an explicit block-local event offset down
through `seq_play()`, `seq_nd_due()`, `seq_nd_start()`, `seq_ratchet()`
and `seq_step()`, rather than using a global "current offset" that can be
overwritten by nested or subsequent events. The audition path is stopped
preview, not a transport event, and should remain outside the live batch.
The same event ordering must be preserved for note-off-before-note-on
retrigger, slide transitions, ties, and ratchet repetitions.

No sequencer code was changed in this audit. The next code change must add
host-tested internal and external clock offset calculators first, then thread
their results through the actual sequencer call graph. Until that lands,
sequencer and arpeggiator events remain outside the Rings staging batch.


## Note-event batch overflow contract (14 December 2026)

Capacity exhaustion now poisons the entire block-local batch: it sets
`overflow`, clears `count`, and rejects all later appends until the next
block reset. Atomic multi-event append follows the same rule when capacity
would be exceeded. Invalid event data still rejects that append without
poisoning an otherwise valid batch.

This deliberately chooses a whole-block drop over a truncated event prefix.
When the production Rings consumer is added, it must check `overflow` and
skip the block's staged note events as a unit; it must not render the
remaining prefix. The current firmware still has no Rings note-batch
consumer, so this is a tested staging contract, not a live audio behavior
change. Capacity remains 16 pending measured worst-case event-rate analysis.


## Event-batch capacity audit (14 December 2026)

The current capacity of 16 is not yet a defensible production limit. The MIDI
input path has a 64-entry timestamped ring, and `events_block()` drains every
queued packet in one block. A single MIDI note can expand to a chord; a repeated
note can first release its previous chord and then start the replacement chord.
Consequently, a dense backlog can generate substantially more than 16 staged
note events in one block. The future sequencer adapter adds another burst
source: up to four-note chords, release/retrigger pairs, and ratchet repeats.

The new poison-on-overflow behavior makes this failure explicit and prevents a
partial event prefix from being treated as complete, but it does not make the
capacity sufficient. Do not connect the production Rings renderer while the
16-event limit remains unmeasured. Next, derive a defensible per-block bound
from the actual MIDI queue admission/drain rules, chord fan-out and sequencer
timing; then choose a bounded representation that fits the target RAM budget
and test both maximum accepted load and deterministic whole-block overflow.


## MIDI note-event capacity bound and grouped representation (14 December 2026)

The pinned `felucca-bsp/chip/usb.c` defines a 64-entry MIDI input ring
(`MQ = 64`). The firmware drains the queued packets in `events_block()`.
A MIDI note-on can expand to at most four chord tones. If it repeats a note
already held on that channel, `midi_release()` stages up to four note-offs
before `midi_play()` stages up to four note-ons. Therefore a full 64-packet
backlog can require up to 512 individual note events (64 × 8), before
sequencer events. At six bytes per individual event, that is 3,072 bytes of
event storage, which is not an acceptable unexamined increase against the
FM-1 RAM reserve.

A compact grouped operation stores up to four notes in one 10-byte record.
The MIDI-only upper bound is 128 groups (two groups per packet: a release and
an onset), or 1,280 bytes of group records plus a four-byte batch header. The
new host-tested `rings_note_group_batch.h` primitive has that capacity,
stable same-sample ordering, input validation, and whole-block poison-on-
overflow semantics. The test drives the full 64-packet repeated-four-note
chord case and verifies the 128-group bound.

This is a measured structural bound for the MIDI source only, not a final
production capacity: sequencer step transitions, ratchets, gate releases,
and other sources must be bounded separately and included before any
production consumer is connected. The original single-note batch remains
unchanged; grouped staging is a tested alternative primitive, not yet wired
into MIDI or sequencer dispatch.


## Internal sequencer offset boundary rule (14 December 2026)

Internal sequencer phase is advanced by audio samples; external MIDI clock
phase is not. The new segment-offset helper supports multiple step segments
within one audio block by adding a caller-maintained cumulative `block_elapsed`
to each step-local offset. Segment end is exclusive: an event exactly at the
block end is deferred to offset zero of the next block, rather than producing
an invalid sample offset equal to the block length. A threshold already behind
the segment's starting phase is treated as due at that segment's start.

This is a pure timing primitive with host tests. It does not yet thread offsets
through `seq_step`, `seq_play`, NUDGE/TIME, ratchets, or gate release. Those
callers must maintain the cumulative segment position explicitly; external
MIDI-grid advances must continue to use a separate timestamp-derived mapping.


The same exclusive-end convention is now covered for sequencer gate countdown:
a gate with fewer than one block of samples remaining releases at that exact
sample offset; a gate expiring exactly at the block boundary carries a zero
count into the next block and releases at offset zero there. This helper is
tested independently and has not yet replaced the current `seq_tick()`
gate-release path.


For NUDGE/TIME specifically, the due point is the earlier of its latched
threshold and the current step boundary, matching `seq_nd_due()`'s existing
"threshold or step end" rule. A boundary can be emitted at its exact sample
when the block continues beyond it; a due point exactly at the audio block end
is deferred. The pure helper and these boundary cases are host-tested, but
`seq_nd_due()` has not yet been modified to call it.


## Sequencer note-dispatch integration map (14 December 2026)

A direct source audit of `firmware/src/seq.c` confirms the remaining gap is
not just calculating offsets: the sequencer currently bypasses the
offset-aware keyboard/MIDI adapters entirely.

- `seq_tick()` is the only block-level timing owner. It receives audio-sample
  advance for the internal clock, but replaces that value with
  `midi_grid_advance()` units when external clock is selected. The original
  audio block length must be retained separately; external grid units must
  never enter the internal sample-offset helpers.
- Step-start dispatch flows through `seq_play_on()` or `seq_nd_start()`,
  then `seq_play()`, then `seq_step()`.
- Latched late/early NUDGE and TIME events are fired by `seq_nd_due()` before
  the current step-end test. Their event point is the earlier of the latched
  threshold and the current step boundary.
- Ratchet repeats are dispatched by `seq_ratchet()` after the step loop and
  call `seq_step()` again with `SEQ_REP`. The current implementation can
  process at most one ratchet per `seq_tick()` call; offset work must preserve
  that behavior initially rather than silently changing density.
- Gate expiration is handled before the step loop. Its release offset is the
  prior `seq_off` countdown, not offset zero.
- `seq_step()` calls `trk_note_on()` and `trk_note_off()` directly while
  updating `seq_notes`, `seq_n`, `seq_hold`, and `seq_off`. It does not
  call `input_on_at()`/`input_off_at()`. The latter therefore do not provide
  sequencer sample timing.
- `seq_release()` is shared by gate expiry, rests/misses, step replacement,
  and transport stop. An offset-aware implementation needs a block-local
  release variant for in-block events, while stop/preview paths retain their
  existing control semantics.

Implementation rule: pass an explicit, block-local sample offset through
`seq_tick → seq_nd_due/seq_play_on/seq_nd_start/seq_ratchet → seq_play →
seq_step`. Keep a separate explicit offset for gate expiry and every
`seq_release` call that occurs inside the audio block. Do not use a mutable
global "current offset". For Rings only, stage grouped note operations from
the already-resolved `seq_notes` transition; leave the existing legacy
`trk_note_on/off` behavior unchanged for other engines. The group queue must
be reset and drained at a defined block boundary before it can become a
production source.

The helper tests now cover threshold, segment, step-end-clamped NUDGE/TIME,
cumulative block offsets, and gate expiry. They are not yet wired into
`seq.c`; no sequencer note events have been changed or sent to Rings.


### Block staging lifecycle clarification

`events_block(n)` is the block boundary owner. It initializes
`ric_rings_note_events` with the original audio block length before keyboard
and MIDI dispatch, then drains the MIDI packet ring, runs Marbles timing, and
calls the sequencer. This is the correct future lifetime boundary for a
unified MIDI + sequencer Rings event batch; it must not be reset inside
`seq_tick()` or once per track.

The original `n` is the audio sample count. In external-clock mode,
`events_block()` replaces `seq_n` with a MIDI-clock-derived advance, and
`seq_tick()` then maps that through its MIDI grid. Those values are transport
units, not sample offsets. The original block `n` must therefore be carried
separately if an external-clock event is eventually mapped from captured MIDI
pulse timestamps. Internal-clock mode keeps `seq_n == n`, so its sample
timeline can be derived from the original block length.

The grouped batch currently exists only as a tested type. Before wiring it,
choose one unified block-local representation rather than adding a second
1.3 KiB static queue alongside the existing MIDI note queue without a RAM
measurement. A natural next design is to convert existing single-note MIDI
operations into one-note groups and let sequencer chord transitions use
multi-note groups in that same storage. This keeps one reset point, one
ordering rule, and one overflow policy for all Rings note sources.


## Minimum sequencer interval and audio-block bound (14 December 2026)

The timing constants have now been checked against the target source:

- `CTL == 32` samples is enforced by a compile-time assertion in
  `firmware/src/voice.c`; `audio.c` renders each half-buffer in CTL-sized
  blocks.
- `G_BPM` is constrained to 40..240 BPM in `params.c`.
- `P_SDIV` uses the append-only `N_DIV` table. Index 3 is 1/32, the
  shortest division, and `fx.c` maps it to one eighth of a quarter note.
- Track plus global swing is clamped to 100. `swing_step_len()` shortens
  odd steps by `floor(base * 100 / 250)`, leaving 60% of the straight
  interval (with integer truncation).

At the fastest tempo and shortest division, the quarter-note interval is
approximately 11,025 samples at 44.1 kHz. The straight 1/32 interval is
1,378 samples; maximum swing subtracts 551, leaving a shortest odd interval
of **827 samples**. This is much longer than one 32-sample control block, so
there can be at most one ordinary step-boundary crossing per track per
internal-clock block.

That does **not** yet establish the maximum number of note-group operations
per block. A block can also contain latched NUDGE/TIME due events, a gate
release, and the post-loop ratchet dispatch (at most one ratchet call per
`seq_tick()`). In addition, the NUDGE due handler checks both late and early
events before the boundary test. The unified queue capacity must account for
coincident due events and note releases as well as the single ordinary
boundary. External-clock mode remains a separate problem: its grid advance
is not a sample count, and this internal-clock interval calculation must not
be applied to it.

The constants and arithmetic above are source-audited. The 827-sample
minimum is a timing bound, **not** a final event-queue capacity. No production
sequencer routing or queue capacity has been changed.


### Provisional internal-clock group-operation ceiling

The current dispatch structure gives a conservative internal-clock estimate for
one Rings track in one 32-sample block:

- MIDI: at most 64 queued packets, with a repeated-chord note-on able to
  produce one release group and one onset group: **128 group operations**.
- Keyboard: at most 27 changed key slots in `keyboard_block()`: **27 group
  operations**, each representing up to four chord notes.
- Sequencer: `seq_nd_due()` can dispatch its latched late and early events,
  the step loop can cross at most one ordinary boundary at the 827-sample
  minimum interval, and `seq_ratchet()` makes at most one repeat dispatch
  after the loop. That is at most four `seq_step()` dispatches in this
  internal-clock model. A step can transition up to 12 notes (four pitched
  notes plus eight lane hits); at four notes per group, a release plus an
  onset is at most six groups per dispatch: **24 group operations**.
- Gate expiry before the step loop can release up to 12 held notes:
  **3 additional groups**.

This gives a **provisional 182 group-operation ceiling** (128 + 27 + 24 + 3)
for the internal-clock source paths audited so far. A 192-entry batch would
cover that arithmetic at 10 bytes per group plus a 4-byte header (1,924
bytes). This is a capacity candidate only, not an approved implementation:
external-clock advancement, panic/all-notes-off and routing-change cleanup,
Marbles T1/T2 strum staging, and the exact unified-queue semantics still need
their own bounds. The current production path does not consume this grouped
batch, and no queue allocation has been increased.


## External-clock, arpeggiator and global-release capacity audit (14 December 2026)

The external clock path has a hard per-block musical-phase cap, but that does
not make its note-event bound equal to the internal-clock bound:

- `midi_clock_advance()` caps its returned fixed-grid advance at
  `MIDI_CLOCK_GRID / 2` (half a quarter note, 12,000 units).
- `seq_tick()` converts that advance through its per-track fractional grid.
  At the fastest supported tempo and shortest division this is approximately
  four ordinary step intervals per block. The existing internal-clock
  827-sample minimum is not itself the external-clock proof; the external
  conversion and phase cap must be tested together.
- NUDGE/TIME checks and the one post-loop ratchet dispatch can add events
  beyond those ordinary boundaries. The previous 182-group estimate used
  the internal-clock four-dispatch allowance and must not be treated as a
  combined internal/external maximum.

A further omission is the arpeggiator. In external-clock mode,
`arp_step()` calls `arp_external_due()`, whose `while` loop can call
`arp_fire()` repeatedly while accumulated phase spans multiple periods.
An ARP CHORD fire can release up to three companion notes and start up to
four notes. The maximum rate, converted phase advance, gate releases and
retrigger semantics therefore need their own worst-case bound. ARP note
events are still not wired into the Rings event batch.

Marbles currently consumes at most one generated event per audio block:
the timed queue may retain a backlog, but `events_block()` calls
`marbles_timed_event_queue_take()` once. External pulse ingestion is capped
at 64 pulse offsets per block and the Marbles transport emits one event per
six accepted pulses. This bounds the current generator hand-off to one
delivered event per block, not the entire clock-derived backlog. If that
event becomes a Rings strum, it needs a distinct trigger event type or a
separately bounded trigger lane; it is not a note-on group.

Global releases cannot be represented as ordinary per-note group operations
without a potentially large expansion:

- `midi_route_block()` reconciles all 16 MIDI channels and scans 128 notes
  per channel when a channel changes owner. In the unconstrained worst case
  this can call note release up to 2,048 times at block offset zero.
- `panic_req` and MIDI input overflow use track-wide cleanup
  (`trk_all_off()` / ownership reset), not a bounded chord-sized release.
- Sequencer stop and track/engine changes also have track-level release
  semantics which must not be expanded into hundreds of note events.

The unified Rings hand-off therefore needs a compact block-boundary
track-release/all-notes-off control (applied before same-block new note
events), rather than charging every release against the note-group capacity.
It must clear input ownership without hard-resetting the Rings resonator or
cutting its natural tail.

**Capacity decision: still open.** The 192-group candidate is not accepted.
Before allocating a production queue, calculate the external-clock sequencer
and ARP maxima from the exact parameter limits and conversion helpers; add
the grouped MIDI, keyboard, sequencer, ARP and Marbles-trigger bounds; define
the compact global-release ordering; and compare the final fixed storage
against measured target RAM headroom. No queue capacity or production
routing was changed by this audit.


## External ARP burst bound under live RATE changes (14 December 2026)

The previous estimate of roughly eight external ARP fires per block is valid
only while the ARP RATE remains stable. It is not a safe production bound.

Source facts:

- `midi_clock_advance()` caps external musical phase advance at
  `MIDI_CLOCK_GRID / 2`, i.e. half a quarter note per audio block.
- External tempo is accepted from six-clock intervals of 62..375 ms and
  `midi_beat_samples` is clamped through the BPM range 40..240. At 44.1 kHz,
  the fastest quarter is 11,025 samples.
- `P_ARATE` uses the append-only division mapping in `div_samples()`.
  The slowest supported division is 16 quarter notes (division index 9);
  the fastest is 1/32 note (index 3, quarter / 8).
- `P_ASWING` is 0..100 and `sw = rate_period * swing / 250`, so alternating
  durations range from 60% to 140% of the nominal period.
- `arp_external_due()` accumulates `arp_pos` and drains it with a `while`
  loop. A generic parameter update of `P_ARATE` does not reset or rescale
  `arp_pos`. Tempo changes do rescale it in `midi_clock_pulse()`, but RATE
  changes do not.

Conservative immediate RATE-change bound at 240 BPM, 44.1 kHz:

- Old slow-rate period: 16 * 11,025 = 176,400 samples.
- Maximum old-rate swing duration: 1.4 * 176,400 = 246,960 samples.
- Before the RATE change, `arp_pos` can be one sample below that duration.
- New fastest nominal period: floor(11,025 / 8) = 1,378 samples.
- New fastest minimum swing duration: 1,378 - floor(1,378 * 100 / 250)
  = 827 samples.
- Add the maximum external block advance of 5,512 samples.
- Conservative upper bound: floor((246,959 + 5,512) / 827) = **305 ARP
  fires in one block**.

Each `arp_fire()` can release the previous CHORD's up to four notes (one
four-note group) and start up to four new notes (one group). Thus the
conservative event-group bound for this ARP path is up to **610 group
operations in one block**, plus a possible final gate-release group. This is
a source-derived upper bound, not a claim that such a burst is musically
desirable or computationally affordable. It demonstrates that the current
unbounded drain loop is incompatible with a small fixed note-event queue.

The safe architectural choices are to reset/rebase ARP phase on RATE changes,
or to cap the number of ARP fires processed per block and retain bounded
backlog with explicit overload behavior. Either changes musical timing
semantics and needs tests for rate changes, swing, chord releases, and note
ownership. Do not silently truncate a burst or allocate a 610-entry queue
without first validating target CPU/RAM cost.

**Capacity decision remains open.** The 192-group candidate is rejected as
insufficient for the current external ARP implementation. No firmware
behavior, queue allocation, or production audio routing was changed by this
audit.


### ARP RATE-change sources confirmed

The live RATE-change condition is reachable through more than the front-panel knob:

- `ui_input.c::edit_param()` writes the selected parameter directly to
  `TSEL->p[]`; there is no ARP phase rebase when the edited value is
  `P_ARATE`.
- `motion.c::motion_param()` accepts the early sound-parameter range that
  includes `P_ARATE`. `motion_step()` writes automation/parameter-lock
  values directly to `t->p[id]`, also without rebasing `arp_pos`.
- `midi_clock_pulse()` rescales `arp_pos` when the master tempo changes,
  but the RATE parameter update path does not.

Therefore a pattern can change ARP RATE at a step boundary while external
clock is running and preserve the old accumulated ARP phase. The 305-fire /
610-group calculation above must be treated as a reachable stress case for
the current source, not merely a hypothetical direct-memory mutation.
The fix should centralize ARP rate changes (including automation/locks) so
they either rescale/rebase phase consistently or use a bounded catch-up policy.


### Patch, project, and undo write-path audit

A second pass checked the parameter replacement paths in addition to the
front-panel and motion writers:

- `P_ARATE` is a track parameter with the `N_DIV` enum. Its descriptor uses
  the supported division indices (0..9); `arp_step()` converts the current
  value to samples with `div_samples()`.
- Project restore calls `seq_stop()`, then replaces every track parameter
  from the stored project in `project_restore_runtime()`. This includes
  `P_ARATE`. The project-load path also raises the per-track panic request.
  There is no explicit `arp_pos` rebase beside the parameter replacement.
- `seq_stop()` releases sequencer notes and, in external-clock mode, turns
  off the currently sounding ARP note. It does not itself assign
  `arp_pos = 0`; the only explicit runtime assignments found in `seq.c`
  are the first-held-note sentinel in `arp_add()` and the internal-clock
  due path's reset after firing.
- Sound-preset loading through `apply_preset_to()` does not replace ARP
  settings: it skips parameters marked by `param_kept()`, and ARP settings
  are among the settings retained across sound changes. CLEAN INIT follows
  the same keep policy.
- Sound undo swaps only parameters not marked kept, so it does not restore
  `P_ARATE`. Pattern undo swaps sequence timing parameters
  `P_SLEN..P_SGATE`, not ARP RATE. Motion undo restores the motion records;
  it does not independently rewrite the live parameter outside the normal
  motion application path.
- Project loading is therefore the additional bulk replacement path that can
  change `P_ARATE`. It is preceded by stop/panic handling, unlike the live
  knob and automation paths, but the absence of an explicit ARP phase reset
  should be made deliberate in the eventual central policy.

The current source-level write-path inventory is now:

1. Front-panel parameter edit: direct selected `TSEL->p[]` write.
2. Automation / parameter lock: `motion_step()` writes `t->p[id]`.
3. Project restore: replaces all `t->p[]` values after requesting stop/panic.
4. Sound preset / CLEAN INIT: deliberately preserve ARP parameters.
5. Sound and pattern undo: deliberately do not swap `P_ARATE`.

No separate MIDI-CC writer for `P_ARATE` was found in the inspected source
paths; the editor's selected-parameter write and automation are the live
control paths confirmed here. This is a source audit, not proof that every
external editor protocol or future writer is covered.

**Implementation direction:** keep the existing musical division and swing
rules, but make the ARP scheduler detect a change in its effective timing
configuration before consuming the next block. The detection must cover both
the division and any timing term that changes the interval (at minimum RATE;
SWING should be included because it changes the active duration). Then apply
one documented phase policy before the catch-up loop. Project restore should
also explicitly reset/rebase the ARP scheduler state while its stop/panic
barrier is active. The policy and helper still need tests for internal and
external clock, alternating swing parity, automation/locks, project restore,
and held-note start/retrigger. No runtime behavior was changed by this audit.


### External-clock ARP fractional-grid dependency

The external-clock path has one more state item that a RATE-change fix must
account for:

- `seq_tick()` advances external ARP time with
  `midi_grid_advance(&midi_arp_grid[track], seq_n, P_ARATE)`, then passes
  that converted sample count to `arp_step()`.
- `midi_grid_advance()` carries a fractional conversion remainder modulo
  `MIDI_CLOCK_GRID`. For division indices below 6, it also quantizes the
  quarter-sample value using that division's `DIV_DEN[]` entry.
- Tempo changes already use `midi_clock_scale_phase()` to rescale the
  accumulated ARP sample phase together with the associated grid remainder;
  the tempo path also rescales the currently sounding ARP gate countdown.
- A RATE change therefore affects both the ARP interval used by
  `arp_step()` and the external pulse-to-sample conversion's division
  quantization. The grid remainder is fractional conversion state, not an
  additional queue of due ARP steps. Its treatment must be specified and
  tested rather than accidentally cleared or left inconsistent.
- `P_ASWING` affects the alternating due duration in `arp_step()` but not
  the `midi_grid_advance()` conversion. A scheduler configuration snapshot
  needs both RATE and SWING, while the external fractional remainder is a
  separate clock-conversion state.

The eventual helper tests must cover RATE changes on division indices on
both sides of the `div < 6` quantization branch, nonzero grid remainder,
tempo changes before/after RATE changes, and SWING changes on both
`arp_idx` parities. The currently sounding note's gate countdown is
separately maintained by `arp_off` / `gate_n`; whether a RATE change should
alter that already-started gate is a separate musical policy decision.


### ARP timing-change policy prototype (14 December 2026)

The current preferred policy is **restart the ARP interval on RATE or SWING
change**, rather than proportionally rescaling the old phase:

- At the next audio-block boundary, compare the effective RATE and SWING
  values with the previous block's snapshot.
- If either changed, set accumulated ARP phase to zero before consuming the
  new block. This prevents a large phase accumulated under a slow division
  from being interpreted as hundreds of due steps under a faster division.
- Reset the external ARP fractional-grid remainder at the same boundary:
  its division-dependent quantization belongs to the old RATE.
- Preserve the first-held-note immediate-fire sentinel. Do not alter the
  already-sounding note's gate countdown; a RATE edit changes future trigger
  spacing, not the duration already assigned to the current note.
- On first observation, only snapshot the current configuration; do not
  disturb existing phase. Invalid RATE/SWING values fail closed.

A pure helper and host test now encode these semantics:
- `firmware/src/rings_arp_timing.h`
- `tests/rings_arp_timing_test.c`

The host workflow compiles this test with C11 warnings-as-errors. This is a
policy prototype and unit-tested primitive only: it is **not yet called by
`seq.c`**, project restore does not yet invoke it, and no live ARP behavior
has changed. Before wiring it into the ISR, test the helper against the
actual external-grid conversion order, first-note sentinel, tempo-change
rescaling, held-note gate, project restore, and repeated automation changes.


The timing helper now also provides an explicit quiescent reset operation for
project/transport restoration. It clears the phase, external fractional
remainder, and configuration snapshot so the first subsequent block snapshots
the restored RATE/SWING values. Its unit test verifies this reset/re-observe
sequence. The reset primitive is not yet called from `project_restore_runtime()`;
the production caller must run while the audio IRQ is masked, after stopping
the old transport and before the new project is published.


**Important integration ordering discovered during the follow-up source review:**
the runtime currently calls `midi_grid_advance(&midi_arp_grid[...], ...,
P_ARATE)` before `arp_step()`. Therefore the RATE/SWING observer must be
called before `midi_grid_advance()`, not merely at the top of `arp_step()`.
Otherwise the first block after a RATE edit would still consume one conversion
using the old fractional remainder and only then clear it. The observer must
receive the effective parameter snapshot, phase, and that track's external
grid remainder before converting the external-clock increment. Internal clock
uses the same observation point so RATE/SWING changes have identical
block-boundary semantics in both modes.


### ARP timing policy is now wired into the source path

The tested timing observer is now called in both runtime and legacy ARP loops
**before** external-clock `midi_grid_advance()`. Each track has its own
configuration snapshot. RATE or SWING edits rebase the accumulated ARP interval
at that block boundary; RATE edits also clear the division-dependent fractional
clock remainder, while SWING-only edits preserve that remainder.

Project restore calls `seq_arp_timing_reset_all()` immediately after
`seq_stop()`, while `fm1_irq_off()` is still active and before restored track
parameters are published. This clears each track's ARP phase, external
fractional remainder, and observer snapshot. The first subsequent block
snapshots the restored RATE/SWING values.

This integration preserves the first-held-note immediate-fire sentinel and
does not alter the currently sounding note's gate countdown. Manual STOP
semantics remain unchanged. The pure helper tests cover reset, RATE changes,
SWING-only remainder preservation, sentinel preservation, and invalid input.
Firmware regression/build verification is pending; this source integration is
not yet a claim of target build success or proof of musical behaviour on device.


### ARP tempo-change ordering audit (14 December 2026)

The pinned source review of `firmware/src/midi_clock.c` confirms that an
accepted external tempo change rescales each track's ARP phase and that
track's fractional conversion remainder using the **current** `P_ARATE`,
before the next `seq_tick()` reaches the ARP timing observer.

The resulting ordering is coherent with the selected policy:

1. A tempo change first preserves the current musical phase at the new tempo,
   using the current RATE's conversion period and fractional remainder.
2. The subsequent block-boundary observer detects a RATE edit, if one also
   occurred, and resets ARP phase plus the RATE-dependent fractional remainder.
3. A SWING-only edit rebases ARP interval phase but preserves the fractional
   conversion remainder, because tempo conversion is RATE-dependent, not
   SWING-dependent.
4. The observer does not modify `arp_off`; tempo changes retain the existing
   behavior of scaling that gate countdown, while a RATE/SWING edit alone
   leaves an already-started gate unchanged.

The observer is deliberately before `midi_grid_advance()` in both ARP loops.
This covers the case where tempo and parameter changes are observed in the
same audio block: tempo scaling is applied first by MIDI-clock ingestion,
then the explicit RATE/SWING rebase is applied before the new block's ARP
increment is converted.

The regression test now includes both the formerly dangerous slow-to-fast
external RATE change (old phase near 247k samples, new fastest 100%-swing
interval 827 samples, maximum 5,512-unit block) and project restoration when
the restored RATE/SWING are identical to the pre-restore values. The rebase
case produces six due fires from the current block increment, rather than the
old-phase burst of roughly 305. The project-reset case confirms stale phase
and remainder stay cleared after the first restored-config observation.

Host verification of these latest test additions is pending. This is still a
source-level timing audit and deterministic helper test, not a live-device
musical test.


### Production renderer seam audit (14 December 2026)

A fresh source read of the current branch confirms the production insertion
point and the work that remains:

- Engine ID 15 is present in `firmware/src/engines.c` as
  `ENG_RESERVED`, and is deliberately absent from `ENGINE_ORDER`. It is
  not a functioning Rings engine yet.
- `voice.c::track_render()` obtains `ENGINES[t->engine]`, clears one mono
  output buffer, then walks the legacy `NVOICE` array and calls the engine's
  per-voice renderer. Its optional `post` callback is also mono. A Rings
  branch must be taken before this legacy voice loop; routing Rings through
  `engine_t::post` would discard the independent OUT/AUX channel structure.
- `fx.c::mix_part()` is the part-level stereo-mix owner. Today it calls
  `track_render()`, then treats the returned voice count as the mono
  part's activity signal, applies tail/mono DIST/INSERT and optional spread,
  and finally applies LEVEL/PAN/MUTE while adding to the stereo accumulators.
  The Rings branch must instead obtain both DSP outputs, preserve them
  separately, apply the documented stereo LEVEL/PAN/MUTE policy, and return
  a meaningful activity/tail signal for the part. It must not run the
  legacy mono DIST/INSERT path on either channel.
- The existing CPU2 mask makes the Rings live part CPU1-owned. That remains a
  required invariant because the C ABI currently owns one global Rings
  Part/Strummer/stream state.
- CPU2 cost estimation currently derives the per-part cost from the legacy
  rendered-voice count and `ENG_VCOST[t->engine % NENGINES]`. Rings has no
  legacy voice count, so production integration needs a separate Rings DSP
  cost/tail contribution; otherwise the scheduler can treat a sounding
  Rings part as nearly free. Rings must remain excluded from CPU2 regardless.

The host-tested `rings_stereo_render.h` is only a conversion-and-mix
primitive. It does not yet own Rings DSP processing, chunking to the Rings
maximum block size, tail detection, engine lifecycle, or the production
mixer call. In particular, its `24000` float conversion reference still
needs an end-to-end comparison against native FM-1 part-buffer values and
mixer headroom before it can be treated as a calibrated production gain.

No production audio path was changed in this audit. The next implementation
must be a single explicit engine-ID-15 branch spanning boot-initialized DSP
state, common note-event handoff, bounded Rings block processing, independent
OUT/AUX stereo mix, and correct activity/cost reporting. It must not create
a second Rings instance or use the mono `post` hook.


### Boot lifecycle and production-link gate audit (14 December 2026)

The build and boot source confirm that the diagnostic link switch is not a
production runtime switch:

- `tools/build.py` defines `RIC_LINK` only from `FELUCCA_RIC=1`. That
  path links and retains the C ABI for memory diagnostics and explicitly
  permits an oversized diagnostic image; it is not a releasable runtime
  configuration.
- `FELUCCA_RIC_RUNTIME` is a separate C compile-time option controlling the
  two-live-part migration and CPU2 ownership. Setting it does not by itself
  add the C++ Rings objects to the link.
- `main.c` currently calls only `ric_dsp_link_anchor()` under
  `FELUCCA_RIC`; it does not call `ric_dsp_init()`.
- The correct quiescent boot window is visible in `fm1_main()`: after
  `felucca_init()` has completed RAM/state initialization and before
  `fm1_cpu1_start()` or `audio_init()`. This is the candidate place for
  construction and initialization once a separately gated production link
  exists. It avoids DSP construction, placement-new, or allocation in the
  audio interrupt and prevents CPU2 from racing initialization.
- `audio.c`'s generated engine tables and audio path use the firmware's
  compile-time `FS`; boot must pass that exact rate to `ric_dsp_init()`.
  The Strummer inter-onset interval also needs a documented product value,
  rather than an arbitrary default.

The next build-system change must therefore introduce an explicit production
DSP-link/runtime gate that is distinct from the memory-diagnostic
`FELUCCA_RIC` path. Its target image must be checked against app-slot,
RAM and POOL budgets before enabling the live engine. The existing diagnostic
link's allowance for an oversized image must never leak into the production
gate. Only after that gate has a successful lean target link should boot call
`ric_dsp_init()` in the quiescent window.

No build flags or boot behavior were changed by this audit. The Rings DSP is
still not constructed or connected to audio in the production firmware.


### Target memory gate measurements (14 December 2026)

The FM-1 diagnostic job for renderer-seam audit commit `a7c7d4e`
completed the full Rings/Clouds C++ target link and emitted measured linker
figures. The workflow was later cancelled during the host regression step by
a newer run; the target link and memory-diagnostic steps themselves completed
successfully.

Measured full Rings + Clouds diagnostic image:

- XIP overflow: **29,536 bytes**; diagnostic image 611,100 bytes, above the
  app slot. The build deliberately allows this only for memory inspection and
  writes no firmware package.
- RAM .data + .bss: 59,400 / 73,728 bytes; **14,328 bytes free**.
- POOL: 336,464 / 368,640 bytes; **32,176 bytes free**.
- Retained DSP/storage: Rings Part 61,296 B; Strummer 1,832 B; Clouds
  processor 8,684 B; Clouds large buffer 86,144 B; Clouds small buffer
  32,768 B.
- The separate ordinary lean firmware build (without the diagnostic DSP link)
  remains within limits: image 481,796 B, RAM free 16,404 B, POOL free
  222,920 B. This is not a Rings-enabled build.

This establishes three independent production gates. The full linked image
must recover at least the 29,536-byte XIP deficit plus margin; static RAM and
POOL must retain safe runtime headroom after any additional queues, scratch
buffers and live audio state. The existing 32,176-byte POOL remainder is
particularly important: it is not evidence that arbitrary runtime buffers
fit, and it must not be spent without a complete allocation map.

The diagnostic link includes Clouds storage, including its two recording
buffers. A future production configuration may need independently selectable
Rings and Clouds link/storage features so the initial one-Rings engine can be
validated without accidentally forcing the entire Clouds memory footprint
into every build. This is a build-configuration option to evaluate, not a
decision to remove Clouds from product scope: Clouds must remain optional and
bypassable, with its four modes preserved.

No production link gate or firmware source behavior was changed in this
measurement audit. The current full diagnostic DSP link is not packageable;
the normal lean package does not contain a live Rings renderer.


### Separate production Rings-only link audit (14 December 2026)

The current build controls do not yet provide a production Rings-only DSP
configuration:

- `tools/build.py` has one DSP-link switch, `FELUCCA_RIC=1`. It invokes
  `check_upstream_dsp_compile.py --link-objects`, links the single
  `build/rings-clouds-link/objects.txt` manifest, and allows memory overflow
  for diagnostic inspection. There is no independent production runtime-link
  switch or Rings-only manifest.
- `tools/check_upstream_dsp_compile.py` always discovers and compiles both
  `rings/dsp/*.cc` and `clouds/dsp/**/*.cc`, plus both resource translation
  units and shared stmlib sources. Its link manifest always contains the
  complete combined source set and `rings_clouds_abi.cc`.
- `firmware/cxx/rings_clouds_abi.cc` unconditionally declares the Clouds
  processor storage and both Clouds recording/workspace buffers in
  `.pool`. `ric_dsp_construct()` always placement-constructs the Clouds
  processor; `ric_dsp_init()` always calls its `Init()`. The link anchor
  references all three Clouds allocations, and the exported root table retains
  the Clouds processing and parameter functions.
- `firmware/src/rings_clouds_abi.h` exposes a combined Rings/Clouds ABI and a
  size report that assumes all Clouds fields exist. This interface needs a
  deliberate split or compile-time feature guard if a Rings-only ABI variant
  is introduced.
- The target compile script validates that all four Clouds playback modes
  remain in the pinned header. That validation should remain in CI even when
  a Rings-only firmware image omits Clouds objects/storage; omission from the
  initial runtime image must not delete or narrow the Clouds implementation.

A safe next implementation is a distinct production switch and distinct
object manifest, with the existing `FELUCCA_RIC` diagnostic path left
byte-for-byte in behavior. The production Rings-only variant should compile
and link the five-model Rings DSP, its required stmlib objects, and a Rings-only
ABI/root set, while not compiling/linking Clouds DSP or reserving Clouds
processor/buffer storage. The full diagnostic variant should continue to
compile/link both DSP families and report their combined memory cost. A later
Clouds-enabled production configuration can add Clouds code and storage
explicitly, retaining Granular, Stretch, Looping Delay and Spectral modes.

The first production Rings-only link should be a memory/compile gate only:
no engine ID 15 registration, no boot-time construction, no audio routing, and
no firmware package claim until the corresponding lifecycle and audio-path
gates pass. Compare its XIP, RAM and POOL use against the ordinary lean build
and the existing combined diagnostic map. Do not infer the Rings-only savings
by subtracting the two Clouds buffers alone: the Clouds processor object,
code, resources, ABI roots and alignment also contribute.

No source, build flag, linker behavior, or firmware artifact was changed by
this audit. The existing combined diagnostic and normal lean build behavior
remain unchanged.


### Rings-only target link implementation (14 December 2026)

A separate opt-in memory-only target link has now been added. It is selected
with `FELUCCA_RIC_RINGS_ONLY=1` and is mutually exclusive with
`FELUCCA_RIC=1` and the isolated Rings benchmark diagnostic.

The Rings-only build path:

- Compiles the complete five-model Rings source set and shared stmlib
  translation units, but excludes Clouds DSP translation units and
  `clouds/resources.cc`.
- Writes a separate manifest at
  `build/rings-only-link/objects.txt`; the combined diagnostic continues to
  use `build/rings-clouds-link/objects.txt`.
- Compiles the C ABI with `RIC_RINGS_ONLY=1`. The ABI omits Clouds headers,
  processor storage, both recording/workspace buffers, Clouds construction
  and initialisation, Clouds parameter mailbox/state, and Clouds processing
  roots. The common size-report structure remains ABI-stable and reports zero
  for the three Clouds storage fields in this variant.
- Still validates the pinned Clouds header's four mode identifiers and mode
  setter during the target preparation step. Clouds source and all four modes
  remain in the repository; this configuration excludes them from this
  initial Rings-only image, it does not delete or narrow them.
- Defines `FELUCCA_RIC=1` for the C firmware translation unit so the existing
  boot link anchor retains the ABI, while keeping the Python build in strict
  link mode: no `--noinhibit-exec`, no overflow tolerance, and no firmware
  package is written. A successful link is required.
- Emits separate `rings-only.felucca.map`,
  `rings-only.felucca.sections.txt`, and
  `rings-only.felucca.symbols.txt` diagnostics.

This is deliberately only a link-and-memory gate. It does not enable the Rings
engine ID, call `ric_dsp_construct()` or `ric_dsp_init()`, route audio, or
make a Harbour-testable firmware package. The existing combined diagnostic
path remains unchanged. The first Rings-only target-toolchain run completed successfully. Same-run
combined-versus-Rings-only measurements are recorded below.


### Rings-only target link measurement (14 December 2026)

The strict Rings-only target link and combined diagnostic both passed on the
JieLi PI32v2 toolchain in workflow run
[49273611332](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/49273611332).
They ran as separate steps in the same job and used
`FELUCCA_RIC_RUNTIME=1`, CPU2 enabled, SLICE disabled and `-Os`.

| Target measurement | Combined Rings + Clouds | Rings-only | Difference |
|---|---:|---:|---:|
| App image | 486,124 B | 406,304 B | 79,820 B smaller |
| RAM `.data + .bss` | 58,024 B | 57,428 B | 596 B less |
| RAM free | 15,704 B | 16,300 B | 596 B more |
| POOL used | 310,688 B | 183,080 B | 127,608 B less |
| POOL free | 57,952 B | 185,560 B | 127,608 B more |

The Rings-only image therefore links strictly within the app slot and retains
16,300 B of RAM headroom and 185,560 B of POOL headroom. It clears the existing
4 KiB RAM and 8 KiB POOL reserve checks by a substantial margin. The POOL
difference of 127,608 B is consistent with excluding the Clouds processor
(8,684 B) and both Clouds buffers (118,912 B), plus alignment.

The target compile produced **8 Rings-only/shared-stmlib translation units
plus the C ABI object** (9 objects in the manifest), versus 16 combined
DSP/ABI objects. The updated CI gate also checks that the Rings-only manifest
contains no Clouds DSP translation units and that the resulting symbol table
retains neither `ric_clouds_*` nor `GranularProcessor` symbols; those
exclusion checks passed in the same workflow run.

This proves that a single Rings instance can be linked as a memory-only
production candidate without reserving Clouds storage. It does not prove
live audio integration, DSP initialization at boot, real-time CPU cost,
Marbles routing, or musical operation. No firmware package is generated.
Clouds remains in source and can be linked later as a separate optional
feature with all four playback modes intact.


## Final event-queue sizing gate (14 December 2026)

The earlier 128-entry grouped-note batch is a measured MIDI-only lane, not a complete Rings block queue. Keep it explicitly scoped to MIDI until every other producer has an independently proven bound. Do not enlarge it by guessing a single aggregate capacity.

### Producer bounds and representation

| Producer | Current source-backed finding | Queue treatment |
|---|---|---|
| MIDI note/chord input | USB/TRS MIDI ring is 64 packets. A repeated four-note chord can produce one four-note release group and one four-note onset group per packet: at most 128 grouped operations. | Retain the tested 128-entry grouped MIDI lane. |
| MIDI route/panic/engine/global cleanup | Route reconciliation can release up to 16 × 128 note owners. These are ownership cleanup, not 2,048 independent resonator commands. | Represent as an idempotent block-boundary RELEASE-ALL control; clear Rings input ownership once and let the resonator tail continue. Never fan this out into note groups. |
| ARP | RATE/SWING changes now rebase phase at the next block boundary. The regression test reproduces the former 305-fire stale-phase case and confirms the changed interval produces six fires for the audited maximum external advance (5,512) and shortest interval (827). Each CHORD fire can require one release group and one onset group; include the final gate release in the bound. | Keep ARP in its own bounded lane until the full arp_external_due() and chord/gate call graph is translated into an exact group-operation maximum. Do not assume six fires alone is the complete bound. |
| Sequencer | Internal-clock minimum odd step interval is 827 samples, but external-clock conversion has its own grid and may cross multiple step boundaries. NUDGE/TIME, ratchets, ties, gate expiry and up to 12 notes per step affect the operation count. | Separate sequencer lane; derive a hard maximum from exact external phase and every dispatch path before choosing capacity. |
| Keyboard | 27 keys; current source adapter uses block offset zero pending scan-to-DAC measurement. Chord expansion can fan a key into multiple notes. | Keep source distinct; derive simultaneous transitions and chord release/onset maximum. |
| Marbles | At most 64 accepted external pulse offsets are retained per block; generator advances at most once per audio block and publishes one pending event offset. Its pulse/trigger meaning is not yet translated into a Rings event ABI. | Separate trigger lane from note groups. Do not count a Marbles trigger as a note group or merge T1/T2 into pitch events. |

### Atomic block publication policy

1. Build source lanes independently with explicit sample offsets and source identity. Preserve stable same-sample call order within each lane.
2. Add a compact block-boundary release control rather than enumerating note ownership releases. It clears held-input state but must not reset the Rings Part, Strummer, or resonant energy.
3. Keep Marbles strum/trigger events separate from note/chord groups; their sample positions and T1/T2 identity must survive to the Rings bridge.
4. Validate all lane counts, offsets and payloads before any Rings DSP state is changed. If any lane overflows or fails validation, reject the entire Rings event transaction for that block; never render a partial prefix.
5. Merge validated lanes by sample offset only at the consumer boundary. Define deterministic cross-lane priority for release-all, note-off, note-on and strum before enabling the renderer.
6. Do not allocate these batches dynamically. Measure their static RAM cost against the Rings-only target map and preserve at least the existing 4 KiB RAM and 8 KiB POOL reserves.

### Current decision

The MIDI-only 128-group primitive and ARP RATE/SWING rebase helper are implemented and host-tested. The 192-group provisional aggregate was rejected: it cannot cover the former ARP stale-phase burst, and global release fan-out makes a flat note-event representation wasteful. The next sizing work is to finish exact ARP and external-sequencer call-graph bounds, then keyboard and Marbles trigger bounds. Until those are proven, there is deliberately no claimed final aggregate capacity and no production consumer may treat the current MIDI batch as a complete block transaction.


ARP bound refinement: the source call graph has now been checked through arp_step(), arp_external_due(), arp_fire(), arp_chord(), arp_off() and arp_chord_off(). The 5,512-sample external advance is tested against both alternating swing parities. Six fires remains the conservative envelope obtained by treating every interval as the shortest 827 samples, even though the real scheduler alternates short and long intervals. For grouped note operations, reserve a conservative 14-operation ARP lane: at most two grouped operations per fire (prior chord release and new chord onset), plus one gate release at block entry and one at the external-due tail. This is a capacity bound, not a claim that all 14 operations occur in one ordinary musical block. The host test now exercises both real alternating parities and checks this envelope. The sequencer's external-grid boundary/nudge/ratchet maximum remains unresolved.


### External-clock sequencer bound (15 December 2026)

The external sequencer path is now bounded from the actual conversion and dispatch code, rather than reusing the internal-clock 827-sample argument.

- `midi_clock_advance()` caps one block at `MIDI_CLOCK_GRID / 2` (12,000 of 24,000 units per quarter).
- For the fastest sequencer division, `DIV_DEN[3] == 8`. `midi_grid_advance()` quantizes the quarter to a multiple of eight before conversion, while `div_samples(3)` uses the raw quarter divided by eight. The maximum converted block advance is therefore exactly four straight 1/32 periods; the fractional remainder cannot add another sample.
- At maximum swing (100), step lengths alternate between `base - floor(base * 100 / 250)` and `base + floor(base * 100 / 250)`. Their sum is exactly two straight periods. Exhaustive phase/parity enumeration for every supported BPM (40..240) proves no more than **four step boundaries** can be crossed in one maximum external-clock block.
- The `seq_nd_due()` / `seq_nd_start()` state machine can make a step audible early or late, but each step identity is played at most once: early playback suppresses its normal boundary playback, and late playback is latched. Allowing the current and adjacent step at either block edge gives a conservative maximum of **six step-play dispatches** (four boundaries + two edge-adjacent plays).
- `seq_ratchet()` is called at most once at the end of each `seq_tick()` invocation, even when a step has up to four ratchet hits. Reserve one additional repeat dispatch.
- A step can hold at most four pitched notes plus eight lane hits (12 total). Grouped in batches of four, a transition can require at most three release groups and three onset groups. A gate expiry can independently release up to three groups.

The resulting conservative external sequencer lane bound is **45 grouped note operations per audio block**: `(6 step plays + 1 ratchet repeat) × 6 groups + 3 gate-release groups`. This is an event-operation bound, not a target CPU-time measurement. The new exhaustive host test covers every BPM and both swing parities; it is run in the pinned Rings host workflow.

This bound applies to the single Rings live track. It does not include MIDI input (separate 128-group lane), ARP (separate 14-operation lane), keyboard, global RELEASE-ALL control, or Marbles triggers. It does not authorize a single aggregate queue or production consumer until all lanes and their cross-lane ordering are defined and statically budgeted.


### Keyboard chord lane bound (15 December 2026)

The hardware keyboard scan exposes 27 key bits. `keyboard_block()` computes one XOR mask against the prior scan and visits each changed key exactly once, so a scan can produce at most 27 key transitions total (not 27 presses plus 27 releases). `key_on()` and `key_off()` retain the exact chord started by each key; `chord_build()` is capped by `CHORD_MAX == 4`. The maximum source-lane representation is therefore **27 grouped operations carrying at most 108 individual note members**. Each key's chord is one group of up to four notes; key-down and key-up for the same key cannot occur in one scan. MIDI-local duplicate ownership can only reduce the number of emitted members.

Keyboard events currently use sample offset zero because scan-to-DAC timing has not been measured. When ARP mode is active, keyboard input updates ARP held-note state instead of directly publishing Rings note events; those generated ARP notes remain in the separate ARP lane. The new host test asserts the 27-transition / 108-member upper envelope. This is a source-lane bound, not a statement that the hardware can physically change all 27 switches simultaneously.


### Marbles trigger publication bound (15 December 2026)

`events_block()` accepts at most 64 external MIDI-clock pulse offsets in one block. The transport emits one due event per six pulses, so with the worst starting phase (five pulses already accumulated) a 64-pulse block can enqueue at most **11 timed Marbles events**. The timed backlog is a separate 64-entry FIFO; batch insertion is atomic and clears/rejects the batch on overflow. `events_block()` consumes at most one queued generator event and calls `marbles_engine_next()` at most once per audio block. In internal-clock mode, the generator's minimum interval is bounded below by one eighth of `div_samples(2)`; at 240 BPM this is still greater than the 32-sample control block, so no more than one event becomes due per block. The eventual Rings-facing trigger lane therefore needs capacity for **one published event per block**, while the clock-to-generator backlog must retain its existing 64-entry bound and overflow/reseed behavior. The new host test verifies the 11-event external burst, one-event publication, and retained backlog.

The generated event currently contains note, gate, pulse and step metadata. It is not yet translated to the requested Rings X1/X2/X3/Y/T1/T2 control stream or a T1/T2 strum ABI. This bound does not claim that Marbles routing is complete.


### Bounded event transaction prototype (15 December 2026)

The source-backed lane bounds are now represented by `firmware/src/rings_event_transaction.h`:

- MIDI: 128 grouped chord operations.
- Sequencer: 45 grouped note operations.
- Keyboard: 27 grouped chord operations.
- ARP: 14 grouped note operations.
- Marbles: two distinct strum slots (T1 and T2), while the current generator publishes at most one event per block.
- Global cleanup: one idempotent RELEASE-ALL control, never expanded into 2,048 per-note releases.

The transaction keeps producer lanes separate and merges them without copying into another event array. Equal-sample note operations follow the existing `events_block()` producer order (keyboard, MIDI FIFO, sequencer, ARP); each lane preserves insertion order. T1/T2 strums follow note/pitch updates at the same sample. RELEASE-ALL is the first block action. Any malformed event or lane overflow poisons the transaction; validation then fails and the consumer cannot retrieve a partial prefix.

The transaction's static storage is bounded by the lane capacities and the host test enforces a 2,200-byte ceiling. This is comfortably below the Rings-only link's previously measured 16,300-byte RAM headroom, but that map predates this prototype: a target link with the transaction actually allocated is still required before claiming the final RAM margin. The header is a host-tested queue primitive only. It is not yet allocated in production, wired to `seq.c`, or consumed by a Rings audio renderer; sample-offset adapters and the final DSP handoff remain separate work.


The transaction prototype's measured host `sizeof` is **2,170 bytes** (214 note-group slots, two strum slots, lane headers and transaction flags). Relative to the Rings-only map's earlier 16,300 bytes of free RAM, a future `.bss` allocation of this exact object would leave approximately 14,130 bytes before any other changes. That is only an arithmetic headroom estimate: the object is not yet allocated in the firmware image, so a strict target link with the actual storage symbol is still required to verify linker placement, alignment and final reserves. Host workflow #306 passed the transaction test and all other pinned Rings host checks: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/49392451930.


### Pinned Rings Part pitch semantics (21 December 2026)

The pinned upstream DSP revision is `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`.
Its native `rings::PerformanceState` contains one scalar `note` (semitone
units), one `tonic`, one `fm` offset, one chord selector, and boolean
strum/exciter flags. There is no note array, note-owner table, MIDI note-off
input, or polyphonic held-note interface in `Part::Process()`.

The Part's `polyphony` setting is not a multi-note input API. On each
`performance_state.strum`, the Part stores the current filtered scalar note
in its active resonator voice and rotates the active voice (or follows its
three-voice ping pattern). Each rendered voice then uses its stored note plus
the shared tonic/FM offsets. Consequently, overlapping source notes cannot
be passed through as simultaneous independent held pitches by simply filling
the existing C ABI performance snapshot. The reducer must choose a single
current scalar pitch for each sample interval; strum articulates that pitch
and Rings' own resonators preserve their natural decay.

The upstream `NoteFilter` also smooths pitch changes, with separate attack,
post-trigger and transition constants. A sample-accurate Part-call boundary
therefore establishes when a new target pitch/strum is presented; it does not
mean the resonator frequency jumps without the native filter's response.

Implementation constraints for the reducer:

- Preserve owner identity by source and owner ID, and release only the
  matching owner. A repeated pitch held by two independent owners must remain
  active until both owners release.
- Reduce the active ownership set to one deterministic scalar pitch at each
  event boundary. The arbitration rule (for example, newest active owner wins)
  must be explicit, stable under same-offset ordering, and covered by tests;
  do not pretend the upstream Part accepts a chord of simultaneous notes.
- A chord group represents one owner with up to four pitches, but the Part
  still receives one scalar note. The adapter must define which chord member
  becomes the scalar pitch and how a RETRIGGER behaves without changing owner
  identity. This is a product-level policy still to be fixed in the reducer,
  not behavior supplied by upstream Rings.
- Note-off, MIDI channel bulk release and RELEASE-ALL alter only the reducer's
  held-input state. They must not reset the Part, Strummer, active resonator
  voices, or output-tail tracking.
- Call the Part adapter at each effective scalar-pitch change and each T1/T2
  strum boundary, with chunks no larger than 24 Rings frames. Preserve the
  current Strummer's block-level onset semantics separately; do not run it
  once per arbitrary note chunk or overwrite explicit note-trigger state.
- Keep drum-lane hits out of this reducer. Only MIDI, keyboard, sequencer and
  ARP source lanes are eligible.

This API inspection is based on the exact pinned upstream headers and
`Part::Process()` implementation, not an assumed generic polyphonic synth
interface. No reducer, production route, or firmware behavior was changed by
this audit.


### Deterministic scalar pitch reducer prototype (21 December 2026)

Added `firmware/src/rings_pitch_reducer.h` as a bounded, host-tested reducer
for the upstream Part's single scalar pitch input. It stores up to 64 active
(source, owner ID, pitch) claims and selects the most recently activated owner.
A chord group receives one shared activation age; when its members tie, the
highest MIDI pitch is selected deterministically. A note-off removes only the
matching source/owner/pitch claims, allowing the previous active owner to
become selected again.

The reducer also:
- Requires every chord member to exist before accepting RETRIGGER, and
  applies the retrigger atomically.
- Uses the MIDI owner ID's physical source-note identity when applying a
  channel-scoped bulk-release mask. This matters when a chord maps one physical
  MIDI key to different output pitches.
- Clears only reducer ownership on RELEASE-ALL; it has no access to or reset
  operation for the Rings Part, Strummer or resonator tail.
- Fails closed on owner-capacity exhaustion rather than publishing a partial
  chord or selected-pitch state.

The 64-owner bound is a prototype ceiling, not a proven maximum for all
simultaneously held MIDI/keyboard/sequencer/ARP claims. It must be reconciled
with the producer bounds and target RAM map before production allocation.
The reducer returns a scalar MIDI note and articulation indication; mapping
that note to Rings' native `PerformanceState.note` units, merging every
transaction action at its sample offset, and splitting the actual Part calls
are still separate integration work. This reducer is not yet called by the
audio path, and engine ID 15 remains disabled.


### Sample-ordered pitch timeline adapter (21 December 2026)

Added `firmware/src/rings_pitch_timeline.h`. Given a validated event
transaction, it walks the existing transaction cursor in its established
order and reduces each note group, MIDI bulk-release mask, RELEASE-ALL and
T1/T2 strum into a caller-owned sample-offset timeline. Same-offset keyboard,
MIDI FIFO, sequencer and ARP ordering is retained; strums follow note updates.
The timeline capacity is derived from the validated transaction lane bounds
(233 actions maximum, including a block-start RELEASE-ALL).

The builder works on a copy of the ownership reducer and commits that state
only after every action has been reduced successfully. Its timeline output is
valid only when the function returns success. The host test covers same-sample
ordering, strum observing the pitch selected at that offset, channel release,
block-start RELEASE-ALL and rejection of an unvalidated transaction.

The new reducer and timeline tests both pass in pinned-Rings host workflow
[50700344276](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50700344276).
This remains a host-tested event-planning layer: it does not yet call the
Rings Part, map MIDI note numbers to native Rings note units, split DSP calls,
or connect the mixer. No production audio route is enabled.

### Part-call adapter source audit (21 December 2026)

The pinned source inspection now closes the scalar-note unit question. In
rings::Part::Process(), the frequency calculation is:

```cpp
float note = note_[voice] + performance_state.tonic + performance_state.fm;
float frequency = SemitonesToRatio(note - 69.0f) * a3;
```

Therefore the reducer's MIDI note number is already in the native semitone
coordinate system: for an untransposed input, assign
PerformanceState.note = float(selected_midi_note), with tonic and fm carrying
separate product offsets. Do not convert MIDI note to Hz, normalised pitch,
or volts at this boundary. A4/MIDI 69 is the DSP's frequency reference (a3).

This does not make the existing Part API sample-accurate for pitch changes.
Part::Process() calls NoteFilter::Process() once per invocation, updates voice
allocation only from the block-level strum flag, then renders the whole
supplied block. Repeatedly calling it on event-delimited segments would
advance the NoteFilter and its median/delay history more often, restart
model interpolation/configuration cadence, and change DSP behavior. It is
not an acceptable substitute for a sample-offset pitch consumer.

The current additive ProcessWithStrumEvents() overlay is also not that
consumer: its event payload carries only T1/T2 source masks, not a pitch or
note-owner transition. Its existing documented two-event support is limited
to single-voice Modal. The firmware C ABI currently exposes only those strum
events to the Part renderer.

Required next implementation boundary:

1. Keep the existing reducer's output in MIDI semitone units and preserve
   source/owner identity outside the Part.
2. Extend the product-owned pinned-source overlay with a block-context event
   API that accepts ordered scalar-pitch changes and T1/T2 strums together.
   It must advance NoteFilter once per original block, not once per
   event-delimited call, and preserve the active voice/strum semantics.
3. Dispatch each event immediately before its sample is rendered while
   retaining continuous resonator, string, plucker, FM envelope, filter,
   interpolator and limiter state. Model-specific trigger hooks must cover
   all five product models.
4. Validate no-event equivalence against legacy Part::Process(),
   offset-zero equivalence, exact event placement, multiple ordered events,
   coincident T1/T2, 1/2/4 polyphony, bypass and parameter continuity against
   the actual pinned C++ DSP before exposing this API through the firmware ABI.
5. Only then connect the timeline adapter. Do not allocate its multi-kilobyte
   object on the audio stack; determine persistent .pool/static placement
   and verify target RAM/link reserves.

The source audit established the pitch units and identified the precise API
gap. It did not change the pinned submodule, add a renderer API, or connect
the timeline to audio. No firmware behavior or target-performance claim
changes as a result.
### Per-model pitch-event feasibility audit (21 December 2026)

Further inspection of the exact pinned Part and model primitives confirms
that a correct pitch-event API must be implemented below Part::Process(),
not by adding another C ABI wrapper around the current block snapshot.

- NoteFilter::Process() is a block-rate state update. It performs one median
  update and one adaptive-lag update per call, then Part copies its resulting
  scalar note into the active voice. Calling it once per timeline event would
  make filter time depend on event count rather than elapsed samples.
- Modal Resonator::Process() computes modal filter coefficients once per
  call and interpolates position over the entire call. The existing frequency
  cursor primitive recomputes coefficients at an event, but Part currently
  calculates and supplies only one frequency per voice for the block.
- String::ProcessInternal() computes delay, damping, dispersion and cutoff
  from one frequency/parameter snapshot, then interpolates selected values
  over the full call. A pitch event needs a state-continuous delay/frequency
  cursor; splitting calls changes interpolation ramps and random-noise
  consumption boundaries.
- FMVoice::Process() owns a per-sample envelope/operator loop and currently
  receives one frequency setting for the block. Its trigger cursor can
  articulate T1/T2, but it does not currently accept a frequency timeline.
- Sympathetic and quantized-sympathetic models derive their string-frequency
  arrays from the shared tonic, voice note and chord setting before each
  voice render. Their event path must update those derived frequencies at
  the exact boundary without reinitialising or discontinuing string state.

The existing overlay is therefore only a partial articulation prototype:
Modal has a limited event-aware resonator path, and single-voice FMVoice and
Plucker paths have trigger cursors. It is not a five-model pitch-event API;
the public C ABI still carries one block-wide PerformanceState.note and
block-wide patch/tonic/FM/chord values. Do not connect the reducer timeline
to this interface yet.

Implementation acceptance criteria are now explicit: a single validated
ordered event stream must carry scalar pitch targets and T1/T2 articulation;
the Part must preserve one block-rate NoteFilter update while model renderers
consume pitch/trigger changes at exact sample positions. No-event output
must remain bit-identical (or have a justified documented tolerance) to the
pinned legacy path. Tests must compare event placement and state continuity
for Modal, Sympathetic String, Inharmonic String, FM Voice and Quantized
Sympathetic Strings, at supported polyphonies 1/2/4, including coincident
T1/T2, multiple changes, bypass, and block-to-block continuity.

This was source inspection and documentation only. No event renderer was
enabled or exposed, and no DSP, firmware, target timing, or audio behavior
was changed.

## Part-level FMVoice pitch-event gate (2026-12-21)

The direct FMVoice frequency/trigger cursor tests pass, including a two-event timeline with a sample-zero anchor and a later pitch target. The direct cursor preserves samples before the later event exactly.

The Part-level FMVoice adapter is **not yet accepted**. Its all-model Part regression produces different FMVoice OUT/AUX samples before a later pitch event, even when both test paths start from the same two-event timeline and the FMVoice internal exciter is disabled. The observed mismatch is larger than the permitted exact-equality gate. This is an integration-layer failure, not evidence that the direct FMVoice cursor itself fails.

Do not weaken the pre-event equality assertion or connect this Part FMVoice event path to production audio until the cause is identified. The temporary trace instrumentation was removed. Next isolate the Part FMVoice renderer setup/state from the direct FMVoice cursor, preserving upstream frequency, ratio, brightness, feedback, position, and damping setup and proving the no-event / constant-event path before retesting a future pitch event.
