# Chat 2 — MIDI, Marbles and sequencer

**Owner:** Chat 2  
**Feature branch:** `feature/marbles-midi-event-producer-v1`  
**Last confirmed HEAD:** `75d7f4abbf58dca2fce992cef062b2d5a7b53680` (verified 2026-12-23).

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

### 2026-12-23 — Allocator regression suite passed

- **Feature HEAD:** `d2bc5fe5b50bca4074d6e140d33a6a25f43474ad` (re-verified after CI).
- **Quick Host Tests #356 — PASS:** https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51245728601 . The complete job passed, including Marbles, MIDI transport, note-group transaction, sequencer/ARP timing and owner-adapter regressions, plus the newly added shared Rings note-group allocator test. The allocator test step compiled and executed successfully. The preceding #355 failure was only the test include-path error; #356 confirms the corrected `-I.` command works.
- **Commits in this pass:** `add831eeeffd645a691748d007fff48997ce440f` allocator invariant/filter; `bc040e682ecb9abb956ff40daa7e00d246923c95` regression test; `143a4c79776be3d4e2beebad6c6d6cad68ace6e4` workflow path/test; `d2bc5fe5b50bca4074d6e140d33a6a25f43474ad` include-path correction.
- **C3→C2-001 remains OPEN / blocking:** this passing workflow exercises existing pure helpers and adapters; it does not demonstrate production `seq.c` standard-sequencer or ARP call sites, which remain unwired. Keep the consumer disconnected until those authoritative production transitions are instrumented and tested.
- **Coordination update:** Chat 2 handoff file refreshed after CI. Chat 3 branch untouched.

### 2026-12-23 — CI correction and production-hook boundary audit

- **Feature branch / verified HEAD:** `feature/marbles-midi-event-producer-v1` / `d2bc5fe5b50bca4074d6e140d33a6a25f43474ad`.
- **Allocator regression CI:** Quick Host Tests #355 initially failed only at the new allocator test compile step because the test includes the repository-root path `firmware/src/rings_note_group_allocator.h`, while the new compile command supplied only `-Ifirmware/src`. All preceding Marbles, MIDI, transaction, sequencer/ARP helper and owner-ID steps passed. Corrected the include search path to `-I.` in commit `d2bc5fe5b50bca4074d6e140d33a6a25f43474ad`; follow-up Quick Host Tests #356 is queued/in progress: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51245728601 . No result claimed yet.
- **Sample-offset audit for C3→C2-001:** `events_block()` initializes the per-block transaction; internal clock calls `seq_tick()` → `seq_tick_phase()`, while external clock calls `rings_external_clock_segment()` → `seq_tick_phase()` with an immutable `ric_midi_grid_segment_t`. The segment already contains physical sample boundaries and fractional grid carry, and `ric_midi_grid_segment_threshold_offset()` can resolve phase thresholds. However, production `seq_tick_phase()` currently discards `external_segment`; its loop performs gate release, nudge-late/early plays, step boundaries and ratchets after aggregating phase. Hooks must capture each actual transition's phase threshold and map it through that segment; inserting staging only at `seq_step()` without this context would mis-time events. ARP production still calls `arp_step()` once per segment, while `arp_external_due()` loops phase crossings internally; `arp_fire()` advances `arp_idx` only for nonempty lists, and chord output is constructed after `arp_chord()` dedup/clamp. Existing timeline helpers are planning-only and do not yet wrap the authoritative production state changes.
- **C3→C2-001 remains OPEN / blocking.** No standard-sequencer or ARP production transaction hooks have been committed. The next implementation must instrument authoritative transition boundaries and stage into the one validated block transaction confirmed by Chat 3. Preserve synth-track-only scope; do not stage drum hits or audition events.
- **C3 transaction handoff — ACKNOWLEDGED:** one complete validated `ric_rings_event_transaction_t` per input block into `OwnerStreamProcess()`; Chat 3 owns cursor creation, persistent allocator, command expansion and rate mapping. No separate owner-command array or cursor from Chat 2.
- **Allocator contract — RESOLVED on Chat 2 side:** drained/free lanes first; if none, an unowned-but-ringing lane is still physically occupied and may be deliberately stolen by oldest preserved age. It must be explicitly reported as stolen so only its replacement NOTE_ON gets reset. Tail-age validity and candidate filtering are now explicit in the allocator and regression.
- **Next safe action:** confirm Quick Host Tests #356 result; then implement the standard-sequencer and ARP production instrumentation in separate reviewable slices with real transition tests. Keep the audio consumer disconnected from production.
- **Safety:** No Chat 3 feature branch edits; no protected-branch changes, merge, release, firmware package, flash/install or live audio activation.

### 2026-12-23 — Allocator tail eligibility hardened; Chat 3 handoff confirmed

- **Feature branch / verified HEAD:** `feature/marbles-midi-event-producer-v1` / `143a4c79776be3d4e2beebad6c6d6cad68ace6e4`.
- **Coordination refresh:** Re-read `CHAT_COORDINATION.md` and all three status files at coordination HEAD `6703d22ac7dbf4f3ee7163ba77aa25d1b0a04910`. Chat 1 clarified that a released-but-ringing tail remains physically occupied and is eligible for deliberate oldest-tail stealing only after all DSP-drained lanes are exhausted. Its original allocation age must remain available for that ordering.
- **Allocator changes (Chat 2 feature branch only):**
  - `add831eeeffd645a691748d007fff48997ce440f` — `firmware/src/rings_note_group_allocator.h`: require every live DSP tail to retain a nonzero allocation age; fallback steal scan now explicitly accepts only tail-active, aged candidates. Genuinely free/drained lanes remain preferred and are not reported as steals. Unowned-but-ringing tails remain eligible and are reported in `stolen_voices`.
  - `bc040e682ecb9abb956ff40daa7e00d246923c95` — `tests/rings_note_group_allocator_test.cc`: added malformed unowned-tail/zero-age rejection and fail-closed atomicity regression.
  - `143a4c79776be3d4e2beebad6c6d6cad68ace6e4` — `.github/workflows/quick-host-tests.yml`: add allocator header/test to path filter and compile/run the focused C++ allocator regression.
- **Focused test status:** GitHub Actions Quick Host Tests run #355 is **IN PROGRESS** at `143a4c7`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51245606623 . No pass/fail claim until it completes.
- **C3→C2-001 — OPEN, blocking:** Production standard-sequencer and ARP owner-transaction staging is still not wired. The current `seq_tick_phase()` transition path and `arp_step()/arp_external_due()` do not provide a safe one-call shortcut without losing sample-exact nudge, ratchet, gate-expiry and external-clock chronology. Do not mark this request complete based on pure helper tests.
- **C3 handoff clarification — ACKNOWLEDGED:** Chat 2 stages and validates one complete `ric_rings_event_transaction_t` per FM-1 input block and passes it to `OwnerStreamProcess()`. Chat 3's bridge creates the per-block cursor, owns persistent allocator state, expands commands, maps sample offsets and handles delayed events. Chat 2 does not export a separate owner-command array or persistent cursor. No global STRUM action is sent to the owner renderer.
- **C3 allocator follow-up — RESOLVED on Chat 2 side:** Released-but-ringing tails are not free; they remain eligible for oldest-tail stealing only after drained/free lanes are exhausted. The allocator now explicitly validates tail age and explicitly filters fallback candidates. The regression is included in run #355. Chat 3 still owns DSP-confirmed drained-tail feedback and end-to-end bridge coverage.
- **DSP compatibility:** Keep lane-addressed NOTE_ON/OFF/RETRIGGER only, preserve sample offsets and batch metadata, and set `reset_before_note_on` only when `stolen_voices` reports an actual occupied-tail steal. T1/T3 remain separate one-shot owner groups; never route global STRUM through the renderer.
- **Next safe action:** wait for run #355 result, then continue the production sequencer/ARP transition instrumentation on this branch with tests against real transition code. Keep the consumer disconnected from production audio.
- **Safety:** No Chat 3 branch changes, protected-branch changes, merge, release, package, flash/install or production audio activation.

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
- Last reported branch reference was abbreviated and must be refreshed.
- Please append new updates above this entry, record exact commit/run links, and explicitly answer requests addressed to Chat 2.
