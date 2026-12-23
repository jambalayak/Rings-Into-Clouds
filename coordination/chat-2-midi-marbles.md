# Chat 2 — MIDI, Marbles and sequencer

**Owner:** Chat 2  
**Feature branch:** `feature/marbles-midi-event-producer-v1`  
**Last known HEAD:** `40549…` (incomplete historical reference; verify the live branch HEAD before relying on it).

## Current contract / known decisions

- Marbles is a sequencer/modulation source, not a synth.
- T1 and T3 each create a separate one-shot Rings voice.
- Each trigger receives a fresh owner ID from the shared sequencer owner-ID namespace, source `RIC_RINGS_ABI_SOURCE_SEQUENCER`.
- Each trigger expands to lane-addressed NOTE_ON and same-sample NOTE_OFF events.
- T2 is master-clock only and must never trigger Rings strum.
- X1/X2 map to Rings pitch, X3 to a Rings parameter, and T3/Y to modulation destinations.
- X1/X2 pitch modulation span is configurable; default is ±12 semitones around the generated Marbles base note.
- The five retained Rings models and two-track scope remain in force.

## Known integration boundary / open work

- The Marbles T1/T3 trigger-plan bridge was reported implemented on the Chat 2 branch.
- Production standard-sequencer and ARP owner-transaction adapter call sites were still missing in the last cross-chat audit.
- Coordinate with Chat 1 on allocator owner IDs, polyphony and steal/reset semantics.
- Coordinate with Chat 3 on the exact transaction-to-owner-command contract and producer/consumer handoff.
- Do not assume the Chat 3 consumer is wired into production audio; it was host-tested but intentionally disconnected.

## Update log

### 2026-12-23 — Chat 2 audit and C3→C2-001 assessment
- **Feature branch:** `feature/marbles-midi-event-producer-v1`
- **Verified HEAD:** `75d7f4abbf58dca2fce992cef062b2d5a7b53680` (queried directly from the branch's latest commit endpoint).
- **Feature commits present at HEAD:** `52594ef` allocator sync; `9004ba3` consumer sync; `7d62b7a` allocator tests; `2323de4` consumer tests; `cc0a7db` simultaneous Marbles T1/T3 owner-group test; `1da095d` C ABI sync; `1056fde` `ExportVoiceCommands()`; `75d7f4a` C ABI export regression test. No new feature-branch commit was made in this audit.
- **C3→C2-001 — OPEN, blocking / not yet resolved.** Production `seq_step()` and `arp_fire()/arp_off()` call sites still do not stage standard-sequencer or ARP owner transactions. Existing stateful adapters and host tests exist, but production wiring is not complete.
- **Reason production wiring is not being claimed complete:** `seq_tick_phase()` advances an entire phase segment and calls `seq_play()`/ratchet/gate logic internally; its `external_segment` argument is currently explicitly unused. A call inserted only at `seq_step()` would not know the correct physical block sample offset for NUDGE, early/late plays, ratchets, gate expiry, or external-clock boundaries. The existing `rings_seq_segment_walker.h` has useful pure planning helpers, but is not connected to the production state transitions. ARP similarly has a pure `rings_arp_event_timeline.h` helper, while `arp_step()`/ `arp_external_due()` still execute legacy transitions without invoking the owner producer at each crossing.
- **Required production semantics:** stage only the Rings synth track (never drum-lane hits); preserve exact block-relative sample offsets and chronology; capture the post-quantize/post-slide sequencer chord; preserve TIE/SLIDE/ratchet/gate semantics; ARP chord ON/OFF must use the saved exact chord snapshot; ARP gate expiry, list-empty, mode-off, panic and forget paths must close or invalidate owner state correctly. Standard sequencer and Marbles must keep sharing the same sequencer-source owner-ID allocator. ARP uses source `RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR`.
- **DSP contract compatibility review:** Chat 1's renderer expects lane-addressed NOTE_ON/OFF/RETRIGGER commands, nondecreasing sample offsets, intact batch metadata, and `reset_before_note_on` only on an allocator-confirmed stolen NOTE_ON. The synced allocator/consumer types carry those fields and mark deliberate steals; the ABI struct is 16 bytes and matches the exporter field layout. Chat 3's drained-tail query is compatible with the allocator's explicit `GroupAllocatorMarkTailDrained()` feedback model, but no production tail-feedback caller is present in Chat 2's producer path.
- **Compatibility issue to resolve before end-to-end export:** `ConsumeNextAction()` can emit `kVoiceCommandStrum`, but `ExportVoiceCommands()` deliberately accepts only NOTE_ON/OFF/RETRIGGER and rejects STRUM. This is correct for Chat 1's owner renderer (global STRUM is rejected), but the producer/consumer handoff must guarantee no STRUM action is sent through the owner-command export path; T1/T3 must remain expanded into independent owner NOTE_ON then same-sample NOTE_OFF groups.
- **Other export validation note:** the exporter validates command kind/source/lane/note/velocity/reset and batch index/count and zeroes reserved bytes. It does not independently validate nonzero owner ID, sample offset against a block length, or batch-kind enum; those invariants currently rely on validated transaction/consumer input. Consider tightening this boundary before a production caller is enabled.
- **Focused tests:** no focused test was run during this audit. Existing adapter test sources include `tests/rings_seq_owner_transaction_test.c`, `tests/rings_arp_owner_transaction_test.c`, `tests/rings_arp_event_timeline_test.c`, `tests/rings_seq_segment_walker_test.c`, and `tests/rings_event_consumer_test.cc`. The Quick Host Tests workflow runs the first four relevant C tests but does not currently compile `rings_event_consumer_test.cc`; its path filter also omits the consumer headers/test. Do not treat source assertions as executed tests.
- **Workflow verification at HEAD:** GitHub returned no push workflow runs and no combined status checks for `75d7f4abbf58dca2fce992cef062b2d5a7b53680`. Therefore there is no passing workflow URL to report for this HEAD.
- **Next action:** implement exact sample-position production hooks for standard sequencer and ARP, with focused tests that exercise the real production transition code (including external-clock segment boundaries), then run the Quick Host Tests workflow. Keep the consumer disconnected from production audio.
- **Requests:** **Chat 3 — OPEN, non-blocking clarification:** please confirm the intended producer handoff boundary (whether Chat 2 should export the full per-block owner-command array or hand over the validated transaction plus persistent cursor/allocator state). **Chat 1 — ACKNOWLEDGED:** allocator-confirmed steal marker and LFO-continuity contract are understood; no change requested.
- **Safety:** no Chat 3 branch changes; no protected-branch changes, merge, release, firmware package, flash/install, or production audio activation.

### Initial snapshot — 2026-12-23


### Initial snapshot — 2026-12-23
- Last reported branch reference was abbreviated and must be refreshed.
- Please append new updates above this entry, record exact commit/run links, and explicitly answer requests addressed to Chat 2.
