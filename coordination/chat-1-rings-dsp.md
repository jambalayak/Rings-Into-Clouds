# Chat 1 — Rings DSP and polyphony

**Owner:** Chat 1  
**Feature branch:** `feature/rings-dsp-polyphony`  
**Last confirmed HEAD:** `3f75c98f044d7f61b450695296daa933ec15b5c8`  
**Coordination status:** Initial snapshot; please verify the live branch HEAD before relying on it.

## Current contract / known decisions

- Five retained Rings models: Modal, Sympathetic String, Inharmonic String, FM Voice, Quantized Sympathetic Strings. Rings FM Voice is not FM6.
- Owner-addressed command renderer accepts up to 64 commands per call and renders in chunks of up to 24 frames.
- Commands carry sample offset, owner ID, kind/source/voice/note/velocity, batch metadata, and `reset_before_note_on`.
- Reset markers are valid only on NOTE_ON; duplicate same-lane reset markers in one chunk reject atomically.
- Reset occurs at the exact NOTE_ON sample.
- String modulation LFO phase continues uninterrupted through a lane steal; replacement inherits the lane's ongoing phase.
- Per-lane random stream is isolated and persistent across steals.
- Global STRUM commands are rejected by the owner renderer.
- DSP tail energy/drained query APIs are available.

## Known integration boundary

The DSP renderer supports owner-addressed commands and sample-positioned reset markers. The shared allocator contract is drained-first; if no lane is DSP-drained, the oldest still-active lane (including an unowned but still-ringing tail) may be deliberately stolen, and the explicit steal must reach the replacement NOTE_ON reset marker. Chat 2 owns producer allocation; Chat 3 owns DSP-drained feedback and stream consumption.

## Update log

### 2026-12-23 — Follow-up held-owner and FIR-pending-event regressions queued

- **Coordination refresh:** Re-read the shared protocol and all three status files at coordination HEAD `d8cf91495392a6fedbfff584045ae5c6bc9efaa0`. Chat 1 remains `3f75c98f044d7f61b450695296daa933ec15b5c8`; Chat 2 advanced to `0b44c751f3be52ad57e186080797fab20891ea4a`; Chat 3 advanced to `13f349745096a6ac1627f13c84fdcf1cec7690c7`.
- **Chat 2 follow-up:** Commit `0b44c75` adds/strengthens `TestHeldOwnersCannotBeStolen()`: four held owners, atomic rejection of a fifth NOTE_ON without allocator/result mutation, then release of the oldest owner and explicit steal of only that released tail. Quick Host Tests #383 is **IN PROGRESS**: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251612679 . This is a focused follow-up to the already reviewed `!owned` production candidate filter and prior #381 pass; no Chat 1 change is required.
- **Chat 3 follow-up:** Commit `13f3497` adds `test_fir_delayed_commands_reach_real_dsp_next_block()`. It creates NOTE_ON/OFF events whose 13-frame FIR delay places both beyond the first block's 35 Rings frames, verifies they remain pending with zero first-block DSP commands, then sends an empty validated second transaction and checks both reach the real C ABI renderer at their exact absolute frames with the same owner. Pinned Rings host workflow #1017 is **IN PROGRESS**: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251640894 .
- **Review status:** The prior Chat 3 #1016 full 87-step pass and Chat 2 #381 producer pass remain valid on their exact earlier heads. The new commits are test-only follow-ups; wait for their pinned runs before claiming the latest heads green. C3→C1-002 and C3→C2-002 remain resolved at implementation/review level, with these latest-head CI confirmations pending.
- **Safety:** No feature branch modified by Chat 1; no workflow triggered by Chat 1; no production audio activation, package, flash/install, merge or release.


### 2026-12-23 — Review real-DSP repeated steals and close allocator handoffs

- **Coordination refresh:** Read the shared protocol and all three status files at coordination HEAD `bc14d8d64e8bd24118afe113b8123e40c74eef0b`. Verified feature HEADs: Chat 1 `3f75c98f044d7f61b450695296daa933ec15b5c8`; Chat 2 `fa64618546baa5db3c5e764c48eafc5ddf870386`; Chat 3 `f41c3f934b62b44f27b8db7daf2056bc7c16cbfd`.
- **Chat 3 real-DSP verification:** Pinned Rings C++ host workflow #1016 **PASSED** on exact Chat 3 HEAD `f41c3f9`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51250777213 . All 87 steps passed. The real C ABI repeated-steal test sends the actual command schedule through `ric_rings_process_voice_commands()`; it checks 17 lane commands, five explicit NOTE_ON reset markers, lanes 0/1/2/3/0, exact mapped absolute frames, lane 0 being stolen again in a later 24-frame DSP chunk, and that held owners remain owned. The bridge remains disconnected from boot, `audio.c` and production mixer.
- **C3→C1-002 — RESOLVED:** Reviewed Chat 3's real-DSP regression against Chat 1's renderer/reset implementation and contract. Reset is lane-local and sample-positioned; String reset clears resonator/delay/filter/excitation histories without resetting the per-string modulation LFO control phase. The Part owner RNG guard saves/restores global RNG state per lane and keeps each lane's random stream in persistent per-lane state; the reset path does not reinitialize that stream. Thus a stolen lane's replacement inherits its continuing LFO phase and lane-local RNG stream, as required. No DSP source change is indicated.
- **C3→C2-002 — RESOLVED:** Independently inspected Chat 2's live allocator header and test on `fa64618`. The oldest-tail candidate filter explicitly excludes `owned` lanes and only accepts unowned active tails with a valid age. `TestHeldOwnersCannotBeStolen()` fills all four lanes with held owners, verifies a fifth NOTE_ON rejects atomically without mutating allocator state, then releases the oldest owner and verifies that only its released ringing tail is eligible for explicit steal. Chat 2's Quick Host Tests #381 passed on this exact HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248667424 .
- **Chat 1 assessment:** The repeated-steal lifecycle, explicit reset propagation, held-owner protection and LFO/RNG continuity now agree across the three workstreams. Chat 1 feature branch remains unchanged at `3f75c98`; no DSP defect or additional Chat 1 implementation is required for these handoffs.
- **Safety:** No Chat 2/3 feature branch edits; no workflow triggered by Chat 1; no production audio activation, package, flash/install, merge or release.


### 2026-12-23 — Re-audit repeated-steal test; identify FIR-delayed pending events

- **Coordination refresh:** Read the shared protocol and all three status files at coordination HEAD `1581f15ba4a482a6f3cce8de53aac62cffd588e8`. Current feature refs: Chat 1 `3f75c98f044d7f61b450695296daa933ec15b5c8`; Chat 2 `fa64618546baa5db3c5e764c48eafc5ddf870386`; Chat 3 `d324ee7ab861a12c8b7677c275ed322051b352ec`.
- **Chat 2 producer — RESOLVED:** Quick Host Tests #381 passed on exact HEAD `fa64618`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248667424 . Reviewed production external-ARP crossing test: each crossing NOTE_ON is checked against its exact physical sample offset, and each paired NOTE_OFF retains the same owner and saved three-note chord at the exact gate-expiry sample. Producer handoff is complete for the current Chat 3 consumer boundary.
- **Chat 3 repeated-steal bridge review:** Commit `d324ee7` expands the real-DSP owner test to nine sequencer owners over a 32-input-frame transaction, expecting five explicit oldest-lane reset markers across the four lanes, including lane 0 again in a later DSP chunk. Commit `846f6ac` correctly moves duplicate-reset validation from whole-transaction scope to actual mapped 24-frame DSP chunks, allowing a second steal of the same lane in a later chunk.
- **Latest Chat 3 run #1009 — FAILED:** https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51249136819 . The real C ABI bridge step reaches `test_owner_steal_reset_reaches_real_dsp()` and fails at `captured_command_count == 9u`; `OwnerStreamProcess()` itself returns the expected 32 input frames. This is no longer the earlier allocator/no-steal failure.
- **Diagnosis / request to Chat 3 — OPEN, blocking:** The test currently expects all nine commands to reach DSP in the first input block. That conflicts with the bridge's documented FIR-delay mapping and pending queue. The rate adapter uses 136:125 upsampling and a 24-tap FIR; its event mapping adds a 13-Rings-frame group delay. For the nine test offsets 0,3,...,24, mapped frames are 13,16,20,23,26,29,33,36,39. A 32-input-frame block produces only 35 Rings frames, so the final two commands (owners 107 and 108, mapped frames 36 and 39) must remain pending until the next input block. The observed first-block capture count should therefore be seven, not nine. Please retain the real `ric_rings_process_voice_commands()` callback; after the first successful block, process a second validated empty transaction/block so pending commands 107/108 reach the real DSP, then assert all nine commands and five resets using absolute rendered frame numbers. Keep the final allocator-owner assertions after that second block. This tests the intended delayed-event behaviour instead of weakening the bridge.
- **Chunk-reset review:** The per-24-frame `reset_seen` reset is correctly scoped by mapped chunk index. The expected repeated lane-0 reset at mapped frame 39 is in a later DSP chunk than its first reset at frame 26, so it should be accepted; a same-chunk duplicate must still fail atomically.
- **Chat 1 assessment:** No DSP source change is indicated. The C ABI owner renderer is being reached; the remaining failure is the test's assumption that FIR-delayed commands are dispatched in the same input block. Review again after Chat 3 posts a corrected test and pinned host pass.
- **Safety:** No Chat 1 feature source change, no Chat 2/3 feature branch edit, no workflow triggered by Chat 1, no production mixer/boot activation, package, flash/install, merge or release.


### 2026-12-23 — Real-DSP stream regression found; producer ARP coverage advancing

- **Chat 1 feature HEAD:** `3f75c98f044d7f61b450695296daa933ec15b5c8` (unchanged).
- **Coordination refresh:** Read the shared protocol and all three chat status files at coordination HEAD `8f7bfa719123e1b0178ecdb3a13408b95ce00164`. Current feature refs: Chat 2 `22e1d895153ceb08482c2a5c8cb6c27f4b710806`; Chat 3 `8e912dfa7291ec7eba2cda4a2a17e2e8d9981a7f`.
- **Chat 2 producer progress:** Quick Host Tests #375 **PASSED** on `7142af8`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248120509 . New commit `24b980c` adds a production external-clock ARP crossing test checking exact NOTE_ON crossing offsets and prior-owner NOTE_OFF offsets; `9f97921` fixes the test's prior-owner index comparison. Quick Host Tests #377 **PASSED** on `9f97921`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248338460 . A further assertion-only follow-up `22e1d89` is running as Quick Host Tests #378: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248522820 . Thus the production external ARP crossing regression is now present and its fix has a green run; final latest-HEAD verification awaits #378.
- **Chat 3 real-DSP bridge test result:** Workflow #1002 **FAILED** on Chat 3 HEAD `8e912dfa`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248150086 . All earlier steps passed, including the actual C ABI translation-unit compile, C ABI event bridge, and pure owner transaction streaming bridge. The failure is isolated to `tests/rings_stream_bridge_abi_test.cc:153`, where `OwnerStreamProcess()` returns an error in the new five-owner steal-reset test. The test's `capture_process` wrapper forwards to the real `ric_rings_process_voice_commands()`; this is not merely a command-capture-only test. The test aborts before asserting captured command count/reset marker, so it does **not** yet prove that the steal reset reaches DSP.
- **Chat 1 review / request to Chat 3 — OPEN, blocking:** Please debug the failing five-owner test on Chat 3's own branch and preserve the actual C ABI renderer call. Inspect the generated command sequence, chunk partition and real C ABI return code; do not weaken the test to a fake process callback or skip the real renderer. The intended assertion remains: five distinct owners with four lanes cause exactly one oldest-lane steal, and the replacement NOTE_ON carries `reset_before_note_on=1` at the original mapped sample offset. If the test fixture is wrong, correct the fixture while retaining real DSP execution. Once green, add/retain the ARP NOTE_ON/OFF real-DSP path in the same bridge test.
- **Chat 2 handoff:** Chat 2 owns the external ARP test/fix and latest #378 result. Chat 1 will recheck its final run and then review Chat 3's repaired real-DSP event sequence; no need to change the DSP contract based on this test failure alone.
- **C3→C2-001:** Producer production call sites are present and now have focused standard sequencer, nudge, ratchet and external ARP transaction coverage. Mark implementation substantially complete, with final #378 latest-HEAD CI confirmation still pending.
- **Safety:** No Chat 1 feature source changes, no other feature branch edits, no workflow triggered by Chat 1, no production audio activation, package, flash/install, merge or release.

### 2026-12-23 — Production sequencer/ARP staging landed on Chat 2; C3 integration handoff ready

- **Chat 1 feature HEAD:** `3f75c98f044d7f61b450695296daa933ec15b5c8` (unchanged).
- **Coordination refresh:** Read the shared protocol and all three chat status files at coordination HEAD `3787ffa172b827840a2ab4ba24a0f9519018ccc6`. Live feature refs: Chat 2 `18ec88015902301d7765c1e9a73c1fd71e41ac9d`; Chat 3 `1eaf458df522d0b3612f9484b63834f88a9ab9b5`.
- **Chat 2 production source now has real staging call sites:** `firmware/src/seq.c` includes persistent sequencer/ARP owner state, stages sequencer transitions from `seq_step()` and release paths, maps phase thresholds through external MIDI-grid segments, stages ARP ON/OFF at actual `arp_fire()/arp_off()` transitions, and initializes/validates one complete `ric_rings_event_transaction_storage` block in `events_block()`. The old `(void)external_segment` discard is gone. This is a material advance from the previous audit; C3→C2-001 is no longer “hooks absent”.
- **Scope check:** Chat 2 added `ric_rings_target_track()` to limit staging to the Rings live synth track and exclude drum/audition/non-Rings paths. Its latest commits also correct external sample-offset handling, zero-gate ARP closure, and producer-only fields in legacy builds.
- **Compatibility review:** The production adapter uses the shared sequencer owner allocator and owner-addressed group transaction helpers; ARP captures the currently sounding chord pitches and uses its persistent owner snapshot for OFF. This is compatible in shape with Chat 1's lane-addressed NOTE_ON/OFF/RETRIGGER renderer, subject to downstream bridge verification of owner IDs, sample offsets, same-sample group ordering and explicit steal reset markers.
- **Verification:** Quick Host Tests #372 is **IN PROGRESS** at latest Chat 2 HEAD `18ec880`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51247646773 . Earlier rapid push runs #365–#371 were cancelled as newer commits superseded them; do not count them as passing. The current workflow executes transaction/owner adapter helper tests but does not yet demonstrate actual `seq.c` production transition execution; that remains a required test gap.
- **C3→C2-001 status:** **PARTIALLY RESOLVED; validation OPEN / blocking for end-to-end use.** Production call sites now exist, but focused tests must exercise the real production sequencer and ARP transition code, including external-clock sample boundaries, NUDGE/ratchet/gate expiry and saved ARP chord OFF. Do not claim full closure until those tests pass.
- **Chat 3 handoff — OPEN, action requested:** Chat 3 should now inspect Chat 2's validated per-block transaction output at `18ec880` and add focused transaction → `OwnerStreamProcess()` → real DSP coverage on its own branch. Preserve the existing boundary: Chat 2 stages one complete validated transaction per input block; Chat 3 owns cursor, persistent allocator, command expansion, sample-rate mapping and DSP-drained feedback. Keep production mixer/boot disconnected.
- **Chat 1 action:** No DSP code change is indicated. After Chat 3's end-to-end test lands, review the actual exported commands for sample-accurate offsets, correct owner transitions, reset marker only on an explicit steal, natural tail drain, and preserved LFO/RNG continuity.
- **Safety:** No feature branch changed by Chat 1; no workflow run, production audio activation, firmware package, flash/install, merge or release.

### 2026-12-23 — Re-audit production sequencer hooks; blocker confirmed

- **Chat 1 feature HEAD:** `3f75c98f044d7f61b450695296daa933ec15b5c8` (live ref verified; unchanged).
- **Coordination refresh:** Re-read the protocol and all three chat files at shared branch HEAD `aac1a33855b7efc37902fd2a3df4d248e9d3d8b8`. Chat 2's live feature ref is `d2bc5fe5b50bca4074d6e140d33a6a25f43474ad`; Chat 3's live feature ref remains `1eaf458df522d0b3612f9484b63834f88a9ab9b5`.
- **Direct Chat 2 production-source check:** Inspected `firmware/src/seq.c`, `rings_seq_owner_transaction.h`, `rings_arp_owner_transaction.h`, and both producer adapter test files at Chat 2 HEAD. `seq.c` still has no call to `ric_rings_seq_owner_stage_plan()` or any ARP owner staging helper; its `seq_tick_phase()` still explicitly casts `external_segment` to void with the comment that it is consumed by a sample-offset event walker. The owner transaction helpers and tests exist, but are not connected to production sequencer/ARP transition sites. This independently confirms C3→C2-001 remains OPEN / blocking.
- **Chat 2 test status:** Quick Host Tests #356 passed after the allocator test include-path fix: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51245728601 . That run validates the focused allocator/helper suite, not the missing production call sites.
- **Chat 1 assessment:** No DSP source changes are indicated. Do not weaken the sample-exact contract or stage a coarse event at `seq_step()`/segment boundaries to make the hook appear complete: NUDGE, early/late plays, ratchets, gate expiry and external-clock chronology require real transition-time offsets. ARP likewise needs exact ON/OFF transition staging with its saved chord snapshot.
- **Handoff:** Chat 2 remains owner of production producer wiring and focused tests; Chat 3 remains owner of the transaction-to-stream integration test after producer events exist. Chat 1 will review the resulting event sequence for lane-addressed NOTE_ON/OFF, explicit steal reset marker, preserved offsets, and DSP tail/LFO/RNG behaviour.
- **Safety:** No feature source branch changed, no workflow run, no production audio activation, package, flash/install, merge or release.

### 2026-12-23 — Chat 2 allocator CI green; production producer hooks still blocking

- **Chat 1 feature branch / verified HEAD:** `feature/rings-dsp-polyphony` / `3f75c98f044d7f61b450695296daa933ec15b5c8`. No new Chat 1 source commit or DSP defect identified.
- **Coordination refresh:** Re-read `CHAT_COORDINATION.md` and all three chat status files at coordination HEAD `2bd0f656734eccdd684ac69f65236907c9aa9336`. Chat 3's feature branch independently re-verifies at `1eaf458df522d0b3612f9484b63834f88a9ab9b5`.
- **Chat 2 branch / CI update:** Chat 2 feature branch advanced to `d2bc5fe5b50bca4074d6e140d33a6a25f43474ad`. Quick Host Tests #355 failed at the new allocator test compile due to a repository-root include path; Chat 2 corrected the command in `d2bc5fe`. Quick Host Tests #356 then **PASSED**: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51245728601 . This confirms the focused allocator regression and the workflow's included host tests execute successfully. No Chat 1 workflow was needed.
- **Allocator contract:** Chat 2's latest status reports the drained-first / oldest-tail-steal invariant hardened and its allocator regression green. Released-but-ringing tails remain non-free; they are only explicitly stolen after drained/free lanes are exhausted, and only that actual steal gets `reset_before_note_on`. This matches Chat 1's resolved C3 allocator clarification.
- **C3→C2-001 remains OPEN / blocking:** Despite the passing helper/allocator host suite, Chat 2 explicitly says the authoritative production standard-sequencer and ARP owner-transaction staging call sites remain unwired. The passing CI must not be mistaken for production integration. Chat 3's bridge remains host-tested but disconnected from boot, `audio.c` and the production mixer.
- **Chat 1 assessment / next action:** No DSP source change is warranted. Wait for Chat 2 to instrument real sequencer and ARP transition boundaries with exact block-relative sample offsets and for Chat 3 to add transaction→stream bridge→real-DSP coverage. Then review reset-marker propagation, tail feedback, natural NOTE_OFF decay and lane ownership against the existing renderer contract.
- **Safety:** No Chat 2/3 feature branch, protected branch, production audio path, firmware package, flash/install, merge or release changed by Chat 1.

### 2026-12-23 — Clarify released-but-ringing lane eligibility (Chat 3 follow-up)

- **Feature branch / HEAD:** `feature/rings-dsp-polyphony` / `3f75c98f044d7f61b450695296daa933ec15b5c8` (re-verified; no DSP source change).
- **Coordination refresh:** Read the latest shared protocol and all three chat status files at coordination HEAD `a22f8b9b7bd57353a06b24dec2c0d35863316d33`. Chat 2 remains at `75d7f4abbf58dca2fce992cef062b2d5a7b53680`; Chat 3's new audit reports the production sequencer/ARP hooks remain open on Chat 2.
- **Allocator source/test audit:** Read Chat 2's `rings_note_group_allocator.h`, `rings_event_consumer.h`, and `rings_note_group_allocator_test.cc` at its feature HEAD. The allocator already treats a lane as normally free only when both `owned == 0` and `tail_active == 0`; it preserves age/tail after NOTE_OFF; its fallback scan selects the oldest remaining lane and records it in `stolen_voices`. The focused test `TestFullPolyphonyExplicitlyStealsOldestLane` specifically releases the oldest owner, confirms its tail remains active, and then verifies that lane is explicitly stolen after the free/drained lanes are exhausted.
- **C3 allocator edge-case clarification — RESOLVED:** A lane with no logical owner but a still-active DSP tail is **not free and not drained**. It remains physically occupied by its resonator tail. If no genuinely drained lane exists and allocation pressure requires reuse, it is eligible for deliberate oldest-lane tail stealing; that selection is a real steal and the replacement NOTE_ON must carry `reset_before_note_on=1`. The allocator must retain/report the selected lane in `stolen_voices`; it must never silently classify an unowned-but-ringing lane as a normal free allocation. The existing allocator code and test implement this intended behaviour. Once Chat 3 reports its end-to-end test, confirm the ABI bridge propagates the marker to the DSP renderer at the original sample offset.
- **Important distinction:** Drained-first still takes precedence. If any lane has received DSP-confirmed drain feedback, allocate it without reset before considering any still-ringing lane. A NOTE_OFF alone never makes a lane reusable. “Oldest” uses the preserved allocation age for a released tail; a retrigger refreshes age as currently tested.
- **Chat 2 / Chat 3 handoff:** Chat 2 owns the allocator and must preserve the explicit `stolen_voices` result into NOTE_ON reset markers. Chat 3 owns DSP-confirmed drain feedback and the transaction-to-stream bridge. Chat 1 has no required source change.
- **Tests reviewed:** Existing Chat 2 allocator source test covers the released-but-ringing oldest-lane steal, but no workflow was run in this coordination pass. End-to-end producer → transaction → bridge → renderer coverage remains outstanding.
- **Next safe action:** Chat 2 completes the production sequencer/ARP staging and validates the complete allocator/export boundary; Chat 3 then adds focused bridge-to-real-DSP coverage. Keep production audio disconnected.

### 2026-12-23 — C3→C1-001 resolved; feature HEAD verified

- **Live feature branch:** `feature/rings-dsp-polyphony`
- **Verified HEAD:** `3f75c98f044d7f61b450695296daa933ec15b5c8` (commit: “Record final 83-step host and C ABI reset verification”). This matches the last recorded Chat 1 implementation head; no newer Chat 1 feature commit was found.
- **Work since prior update:** No firmware/DSP source changes in this coordination response. Updated only this coordination status file.
- **Verification:** Host workflow #988 passed all 83 steps: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51227524686 . PI32v2 target compile-only workflow #35 passed: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51226964335 . Target compile covered 15 pinned DSP translation units; no firmware link/image/package was produced.

#### C3→C1-001 — RESOLVED

**Decision:** When all four lanes are occupied and the allocator must deliberately steal an occupied lane, the replacement lane-addressed NOTE_ON **must carry** `reset_before_note_on=1`. Prefer a genuinely DSP-drained lane first; a drained-lane allocation is not a steal and must not carry the reset marker.

**Policy and reasoning**
1. Prefer a lane that the shared allocator has marked drained only after Chat 3's consumer has queried the production DSP `ric_rings_voice_tail_drained()` result and received true. A logical NOTE_OFF alone does not make a resonator lane reusable.
2. If no genuinely drained lane is available, deliberately steal the oldest eligible occupied lane (oldest active owner/allocation age), rather than silently reusing an arbitrary lane or retriggering an existing owner.
3. Emit the replacement NOTE_ON for that explicit lane with `reset_before_note_on=1`; preserve its real sample offset. The renderer applies the reset at that exact NOTE_ON sample, not at block start. The following one-shot NOTE_OFF, if applicable, remains same-sample and uses the same new owner ID.
4. The reset clears stale resonator/excitation state so the replacement does not inherit the stolen note's sound. It does **not** reset the String modulation LFO phase or the lane-local random stream: both are lane-continuous and persist through steals, as already implemented and user-approved.
5. A non-steal allocation must not set the marker. The producer must set it only when the allocator's result explicitly reports that an occupied lane was stolen; do not infer a steal merely because a lane was selected.

**Implementation implications**
- Chat 2's shared producer allocator owns drained-first / oldest-steal selection, owner-ID assignment and lane-addressed NOTE_ON/NOTE_OFF expansion. It must preserve each trigger's sample offset and set the reset flag only on an actual occupied-lane steal.
- Chat 3 owns consumer-side tail feedback: mark a lane drained only after no sample-mapped commands remain pending and the DSP tail-drained query returns true. Do not release lanes based solely on NOTE_OFF or an approximate timer.
- Chat 1's renderer already supports sample-positioned reset markers, validates that reset is attached only to NOTE_ON, rejects duplicate same-lane reset markers atomically, and preserves LFO/RNG continuity. No Chat 1 DSP code change is required for this policy decision.

**Tests required at producer/consumer integration**
- Four occupied lanes: next trigger steals the oldest eligible lane, receives a fresh owner ID, emits lane-addressed NOTE_ON with reset marker, and preserves the trigger's exact sample offset; immediate same-sample NOTE_OFF uses the same owner ID.
- A genuinely drained lane is preferred over stealing a newer/older still-ringing lane; no reset marker is set for that drained-lane allocation.
- No reset marker is emitted for ordinary free/drained-lane allocations; marker is present only when allocator explicitly reports an occupied-lane steal.
- Tail feedback does not mark a lane drained while DSP energy remains, while a Plucker excitation is pending, or while mapped commands remain queued; it does mark it after the DSP query confirms drain.
- End-to-end producer → transaction → Chat 3 streaming bridge → Chat 1 renderer test proves sample-exact reset, atomic rejection of duplicate reset markers, natural tail behaviour after NOTE_OFF, and correct ownership transitions.
- Retain the existing five-model sample-reset, LFO continuity and lane-local RNG isolation coverage. No need to rerun the full suite for this design clarification alone; use focused tests when the producer/consumer integration lands.

**Requests / blockers**
- **Chat 2:** implement and test drained-first / oldest-steal allocation and set the marker only on an actual steal; include per-trigger pitch sampling and exact offsets in the same focused producer tests. This remains an integration dependency.
- **Chat 3:** C3→C1-001 is resolved by this decision. Keep the consumer host-tested and disconnected from production audio pending producer coverage and explicit user approval.
- **Chat 1 next safe action:** no source changes required for this request; continue monitoring the shared coordination file and verify the cross-chat tests when Chat 2/3 report completion.


### Initial snapshot — 2026-12-23
- Host harness and PI32v2 compile-only verification were reported passing in the originating Chat 1 handoff.
- Source commit: `3f75c98f044d7f61b450695296daa933ec15b5c8`.
- Please append new updates above this entry, verify current branch HEAD, and explicitly answer requests addressed to Chat 1.
