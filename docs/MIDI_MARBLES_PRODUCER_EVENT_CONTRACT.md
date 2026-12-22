# MIDI, Marbles and Sequencer Producer Event Contract

Status: producer-side contract for the Rings Into Clouds FM-1 integration. This document describes the current bounded staging API and the rules producers must preserve. It does not claim that the staging queue is already connected to the live Rings audio consumer.

## Product routing

The product has two live parts:

| Live part | Sound | Legacy serialized project slot |
|---|---|---|
| 1 | Rings | Track 1 (slot 0) |
| 2 | Drums | Track 4 (slot 3) |

The four-slot project format remains a compatibility detail. `NPART_LIVE == 2`, `LIVE_PART_RINGS == 0`, `LIVE_PART_DRUMS == 1`, and `live_project_track()` / `project_live_part()` translate between the two live parts and the preserved project slots. Retired project slots 2 and 3 are not additional live tracks. MIDI routing and UI selection must use the live-part mapping rather than treating every serialized slot as playable.

## Event record

The canonical grouped Rings event is `ric_rings_note_group_t` in `firmware/src/rings_note_group_batch.h`:

- `sample_offset`: zero-based sample index in the current audio block; valid range is `0 <= offset < block_samples`.
- `owner_id`: nonzero source-local identity retained from note-on through note-off, tie, slide or retrigger as applicable.
- `kind`: `RIC_RINGS_NOTE_ON`, `RIC_RINGS_NOTE_OFF`, or `RIC_RINGS_NOTE_RETRIGGER`.
- `source`: MIDI, keyboard, sequencer or arpeggiator.
- `note_count`: one to four unique MIDI pitches.
- `notes[]`: the complete chord owned by this transition.
- `velocity`: 1..127 for note-on/retrigger; exactly zero for note-off.

A chord is one atomic group, not several unrelated single-note events. A group must be validated in full before any consumer mutates voice ownership.

## Ownership rules

- MIDI: `ric_rings_midi_owner_id(channel, source_note)` gives a stable identity for the physical MIDI channel/note press. Chord expansion does not change the owner ID. Note-off releases the exact pitch set captured at note-on, even if the chord/scale configuration later changes.
- Keyboard: `ric_rings_keyboard_owner_id(physical_key)` identifies the physical key, so two keys mapped to the same pitch remain independent.
- Sequencer: allocate an owner at the beginning of a note group and retain it across ties/slides and ratchet/retrigger events. A new independent note group gets a new owner.
- ARP: retain the owner for the full generated note/chord gate; a later ARP group must not release an earlier group.
- Drum hits are dispatched to the Drums live part and are not Rings pitch-owner events.

The legacy voice layer can coalesce equal pitches across producers. That must never collapse the source ownership represented by this contract: one producer releasing a pitch must not silence another producer that still owns it.

## Block lanes and ordering

`ric_rings_event_transaction_t` provides independent bounded lanes for keyboard, MIDI, sequencer, ARP and strum events. Producers submit all events for one block, then the transaction is validated before a consumer iterates it.

- Keyboard capacity: 27 groups per block.
- MIDI note-group capacity: 128 groups per block.
- Sequencer capacity: 45 groups per block.
- ARP capacity: 14 groups per block.
- Strum capacity: 2 trigger records per block.
- MIDI bulk-release capacity: 64 records per block.
- MIDI ordered-event capacity: 144 note/bulk-release/release-all records per block.
- Release-all-at-offset capacity: 16 records per block.
- A note group contains at most four pitches.

Each lane is kept in nondecreasing sample-offset order. Stable insertion preserves submission order for events at the same offset. The merged cursor orders equal-offset events as: block-start release-all; keyboard; MIDI FIFO order (including bulk release and timestamped release-all); sequencer; ARP; then strum. This ordering is part of the contract and must not be changed casually.

MIDI group, bulk-release and release-all records carry a shared monotonically assigned order number so their original FIFO order survives sorting by sample offset. Other source lanes preserve stable order within their lane.

## Overflow and malformed input

No producer may expose a truncated prefix as a valid block.

- A lane that exceeds capacity is poisoned and its count is cleared.
- Invalid MIDI group/bulk-release input poisons the MIDI lane.
- A failed transaction is converted to release-only state by `ric_rings_event_transaction_fail_closed()`: all partial note/strum lanes are cleared and a release-all is requested.
- Consumers must reject an unvalidated transaction. They must not partially apply a malformed or overflowed set of note transitions.
- Producers must keep event offsets inside the current block. An event captured before the block is clamped to offset zero; an event beyond the block is clamped to the final sample by the timestamp adapter.

## MIDI clock and transport

The RIC runtime uses the 24 MHz TIMER4 clock for sample-domain pulse interpolation and audio-block offsets. The six-pulse BPM estimator and loss watchdog retain millisecond timestamps. The sample-domain phase helper handles timer wrap, filtered pulse intervals, duplicate USB poll timestamps, stale/out-of-order pulses, Start reset and Continue phase preservation. Do not replace this with millisecond-only interpolation.

- MIDI Clock (F8) advances the external clock phase.
- Start (FA) resets musical phase and starts transport.
- Continue (FB) resumes from the rendered position and waits for a fresh pulse origin.
- Stop (FC) stops sequencing and releases held state through the normal stop path.
- A lost clock stream must stop playback and clear pending Marbles subdivision/events rather than leave stuck notes.

USB and TRS timestamps must use the same TIMER4 timebase in the RIC runtime. USB messages stamped in one poll may share a timestamp; TRS timestamps are captured when the parser completes a message.

## Marbles source mapping

Required product mapping:

- X1 and X2: summed modulation to Rings pitch.
- X3: Rings parameter modulation (default Structure).
- T1 and T3: sample-positioned random gate outputs; route to Rings strum by default.
- T2: master clock pulse output; it clocks Marbles/sequence timing and is not a Rings modulation or strum destination.
- Y: assignable continuous modulation to Rings destinations: Pitch, Structure, Brightness, Damping or Strum-related modulation.

The existing routing adapter already supports four continuous lanes (X1/X2/X3/Y), independent amount/polarity and the Rings parameter fields Pitch, Structure, Brightness, Damping and Position. The current trigger bridge accepts T1/T3 for Strum. `marbles_outputs.h` now models the second output slot as the T2 master-clock pulse and the third slot as the T3 random gate. The trigger routing table exposes T1/T3 strum routes and fixes T2 to the clock destination.

## Marbles controls and UI

The product-facing Marbles page exposes a Run on/off page and a Clock page with only Rate, Jitter, Length and Steps. Random-generation parameters and X1/X2/X3/Y plus T1/T2/T3 output routing remain internal; raw output names and destination/amount/polarity banks are not user-facing controls. This keeps the user-facing control surface limited to the four requested sequence controls.

## Standard sequencer and drums

The standard sequencer remains available independently of Marbles. Both sources must schedule against the same sample/block timeline, but remain separate event sources with independent owner IDs. Drum steps and MIDI drum notes target the Drums live part only. Rings chord groups and drum triggers must never be cross-routed.

## Required producer-side verification

The focused host suite should cover:

- MIDI note-on/off, repeated note-on, simultaneous notes and same-pitch independent owners.
- Exact chord snapshot release after chord configuration changes.
- Sustain/pedal, CC123, route changes, panic and MIDI queue overflow.
- Sequencer note groups, ties, slides, ratchets and owner reuse/release.
- ARP chord ownership and independent MIDI/keyboard ownership.
- Same-sample ordering, sample offsets at block edges and FIFO order for MIDI release operations.
- MIDI clock interval filtering, timer wrap, Start/Continue/Stop, tempo changes and lost-clock cleanup.
- Marbles output/routing, T1/T3 trigger routing, T2 master-clock timing, X/Y modulation and bounded internal/external transport.
- Standard sequencer operation and Drums-only trigger routing.

## Current integration gaps

The runtime now advances every due Marbles event in chronological order: internal-clock intervals are regenerated after each event (including jitter), and all external-clock events in the block are drained rather than taking only one. Each event publishes its block-relative sample offset, absolute 24 MHz sample timestamp (`sample_ticks`), and X1/X2/X3/Y plus T1/T2/T3 values to a bounded 64-record single-producer/single-consumer queue in `marbles_runtime_outputs.h`. The latest-value seqlock remains diagnostic only. Queue overflow rejects the new record and reports a fail-closed condition to the consumer; it never overwrites unread events. Reset/overflow boundaries capture the producer write index, so records queued after a transport reset survive even if the consumer acknowledges the boundary later. T1/T3 strum triggers are also staged with their sample offsets. The lightweight generator's `note`/`gate` fields are not synth voices and must not be routed as Rings notes.

Do not reinterpret the random `note` field from the lightweight `marbles_engine.h` generator as a Marbles synthesizer voice. The product is a sequencer/modulation source: its output contract is X1/X2/X3/Y control values plus T1/T3 gate events and T2 master-clock pulses. The current event transaction has no dedicated Marbles modulation lane; this must be added and agreed with the audio consumer before the queued X/Y values are applied to live Rings parameters. The audio consumer must drain the SPSC queue in FIFO order, use `sample_ticks` (or the block-relative offset while processing the matching block), and treat pop result 2 as an overflow/reset boundary. `sample_ticks` is computed from the 24 MHz TIMER4 block-start timestamp plus 544 ticks per audio sample; compare it with wrap-safe signed deltas. T1/T3 strum events already use the existing strum lane with their sample positions; T2 remains clock-only.

The existing tests are starting evidence, not proof that every requirement above is already complete. Any new producer behavior must add a focused regression test and run the smallest relevant host workflow before broader CI.


## Producer-path audit: MIDI, standard sequencer and ARP

The current `seq.c` implementation has a deliberate split between the legacy voice path and the newer grouped transaction. The following is an implementation audit, not a claim that these sources have been migrated:

- **MIDI notes:** `midi_play()` and `midi_release()` already stage grouped MIDI ON/OFF records using the incoming channel plus source-note owner identity. The ON record captures the chord-expanded pitch set; the OFF record uses the saved `mchord` snapshot. The live voice path separately calls `input_on_at()` / `input_off_at()` and retains the existing cross-channel / keyboard overlap checks. MIDI sample offsets are carried through note events and timestamped controller releases. Repeated note-on first releases the previous channel/note press, then creates a new press. Pedal-held note-offs are deferred until pedal-up. The remaining work is to prove transaction-side overlap semantics and bulk-release/panic equivalence before removing any legacy dispatch.
- **Standard sequencer:** `seq_tick()` can cross multiple step boundaries in one block; `seq_nd_due()` can schedule late and early NUDGE plays; `seq_ratchet()` can retrigger within a step. `seq_step()` builds a step's complete note/hit set, applies QNT SEQ, chance, REST/TIE/SLIDE and RATCHET rules, then updates the `seq_notes` pitch snapshot and gate countdown. TIE/SLIDE retain the active pitch set; REST/chance failure and replacement steps release prior notes. However, the current function calls `trk_note_on()` / `trk_note_off_owned()` without an event sample offset or a persistent transaction owner ID. `seq_tick()` knows elapsed samples and step position, but does not currently pass the exact crossing offset into `seq_step()` or gate expiry. Therefore a correct migration must first thread an absolute-within-block event position through step starts, NUDGE, ratchets and gate expiries, and must retain an owner across TIE/SLIDE while distinguishing independent/retriggered groups.
- **ARP:** `arp_fire()` emits either one pitch or a CHORD of up to four pitches. `arp_off()` / `arp_chord_off()` release the currently stored pitch set; `arp_step()` decrements the gate and may fire multiple due events when externally clocked. Held-key and latch state is maintained separately in `held[]`, `arp_phys` and `P_AHOLD`. Like the sequencer, the current ARP calls the legacy voice functions directly and has no event sample offset or stable grouped owner ID. A migration must assign a fresh owner to each generated gate, preserve it across its full chord, and timestamp both gate-on and gate-off at their exact within-block positions.
- **Legacy overlap protection:** `note_held_by_other()` consults the sequencer pitch snapshot, ARP pitch/chord snapshot, MIDI ownership map and keyboard chord map before ending a shared pitch. This protection is essential to preserve while moving producers; transaction ownership must become authoritative before legacy note dispatch is removed.
- **Block initialization:** `events_block()` initializes both `ric_rings_note_events` (legacy per-note batch) and `ric_rings_event_transaction_storage` (new grouped transaction) at the beginning of each block. `input_on_at()` / `input_off_at()` still append legacy per-note events for direct, non-ARP Rings input. Keyboard and Marbles strums also stage into the transaction. Do not treat the legacy batch as redundant until its downstream reader is identified and the transaction consumer is confirmed live.

### Safe migration order

1. Keep the current live voice and legacy-batch behavior unchanged while adding focused tests for event timing and source ownership.
2. Add explicit transaction owner state for sequencer note groups and ARP generated gates; do not derive owner IDs from pitch alone.
3. Thread block-relative sample positions through sequencer step crossings, NUDGE early/late dispatch, ratchets, sequencer gate expiry, ARP due steps and ARP gate expiry. Test same-sample ordering and block-edge behavior.
4. Stage complete sequencer/ARP groups (including exact chord snapshots) and validate tie/slide/retrigger semantics against the current voice behavior.
5. Only after the downstream consumer confirms it applies the transaction atomically, switch one producer at a time and compare regression coverage. Remove the legacy note batch only when no live consumer depends on it.

No producer migration should be attempted as a broad replacement: it risks losing exact step timing, chord snapshots, pedal behavior, or same-pitch ownership across producers.


## Sequencer sample-position scaffolding audit

The branch already contains isolated timing helpers and regression tests; these must be reused rather than duplicated:

- `rings_seq_sample_offset.h` maps internal-clock phase thresholds, step-local segments, NUDGE/TIME due points, gate countdown expiry, and externally-clocked phase intervals to block-relative sample offsets. Its segment APIs deliberately treat the block end as exclusive. The external helper maps phase progress proportionally to the physical samples represented by the post-grid-advance interval; internal-clock helpers must not be fed external MIDI-grid units.
- `rings_seq_segment_walker.h` is a pure internal-clock planner for step boundaries and latched NUDGE/TIME events. It has a separate final-active-step ratchet helper. It does not own pattern/chance/tie/slide state and explicitly models the current `seq_tick()` behaviour of checking ratchets once after the boundary loop.
- `rings_seq_owner_transition.h` plus `rings_seq_owner_transaction.h` already model owner-preserving NOTE/SLIDE/TIE/RATCHET transitions and atomic staging. Their tests cover independent owner IDs, slide pitch replacement, retrigger ownership and transaction-capacity failure.
- Focused tests `rings_seq_sample_offset_test.c`, `rings_seq_segment_walker_test.c` and `rings_seq_owner_transaction_test.c` are already wired into Quick Host Tests.

**Production integration is still absent.** `seq.c` does not include or call the sample-offset or segment-walker helpers. `seq_tick()` first converts `n` through `midi_grid_advance()` when external clock is selected, then decrements `seq_off` and advances `seq_pos`; it currently emits gate release before tracking a block-relative offset. The boundary loop calls `seq_nd_due()`, `seq_play_on()` / `seq_nd_start()`, and then one `seq_ratchet()` check, but none receives the physical block offset. `seq_step()` continues to dispatch directly to the legacy note functions.

The safe production adapter therefore needs two parallel coordinates: (1) sequencer phase units, which may be post-grid-advance under external MIDI clock, and (2) physical audio samples elapsed in this block. At each segment, retain its phase-before/phase-after and physical-sample span; map NUDGE/TIME thresholds using the matching internal or external helper; derive gate release from the physical sample countdown; and preserve the current one-final-step ratchet scheduling rule unless a separately tested behavioural change is intended. This must not infer a sample offset by treating post-grid `n` as physical samples.

For external-clock segments, use the exact inverse already provided by `rings_midi_grid_timeline.h`: `ric_midi_grid_sample_threshold_offset()`.

The cursor must be initialized separately for each live track and each chronologically bounded segment. Its snapshot is: physical block start/end; `seq_pos` before the segment; converted phase advance returned by `midi_grid_advance()`; that track's grid remainder before conversion; the segment's `grid_n`; the active `beat_samples()` and DIV denominator; and whether the segment end is included. Do not share one track's remainder with another track, because each `midi_seq_grid[]` has independent fractional carry. `seq_off` is a countdown in the same converted phase units as `seq_pos`: form its due threshold from the segment's starting phase plus the remaining gate, then map that threshold with the same inverse conversion. On an internal-clock segment, the corresponding countdown is directly a physical-sample offset. Keep gate expiry before the transport-stopped early return, matching current `seq_tick()` behaviour.

The existing code checks `seq_nd_due()` against the phase at the end of the segment before testing step boundaries. When multiple boundaries are crossed, overdue NUDGE/TIME events are therefore discovered while walking the crossed steps, but their actual due thresholds remain relative to the segment's starting phase. The cursor must map those thresholds, not the point where the loop happens to discover them. Preserve the current early-event exclusion at the special top/section boundary and the single final-active-step ratchet check. A final segment uses an exclusive end; a segment flushed immediately before a MIDI tempo/transport boundary may include that boundary sample only when the next segment continues within the same audio block. Capture the track's `midi_seq_grid[track].remainder` before calling `midi_grid_advance()`, then pass that remainder, the segment's original `grid_n`, the active `beat_samples()` and `DIV_DEN[P_SDIV]`, the phase threshold, and the segment's physical block start/end to the inverse helper. This reproduces the same integer conversion and fractional carry as `midi_grid_advance()` and returns the first physical sample at or after the threshold. A tempo-boundary segment may include its end only when another segment follows in the same block; the final segment remains end-exclusive. Do not use `ric_seq_external_segment_offset()` for production timing: its proportional phase-to-sample scaling is only an approximation and can disagree with the grid accumulator's integer rounding and remainder. Internal-clock timing continues to use the internal helpers in `rings_seq_sample_offset.h`.

No production `seq.c` behaviour was changed in this pass. The existing helpers are groundwork, not proof of live timestamped sequencer output. The next implementation should connect these helpers to a block-local event-position cursor and test internal clock, external MIDI clock, multi-boundary blocks, NUDGE/TIME, gate expiry, ratchets, TIE and SLIDE against the current playback semantics.
