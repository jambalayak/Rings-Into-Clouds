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
