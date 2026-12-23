### 2026-12-23 — Go: audit existing stereo adapter and refresh producer CI

- **Coordination refresh:** Re-read the shared protocol and all three chat status files. The latest Chat 1 handoff identifies Chat 2 commit `0375f456ac355f39a75e3dd11c9998f5d32a84c3` and Quick Host Tests #387 as the current producer validation.
- **Chat 2 Quick Host Tests #387 — PASS:** The pinned run for exact commit `0375f45` completed successfully: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51253577987 . This validates the scheduled Marbles emission wrapper and its T1/T3 transaction groups at the final legal sample offset; no new producer blocker is visible.
- **Corrected Chat 3 adapter inventory:** The feature branch already contains `firmware/src/rings_float_to_fm1.h`, `rings_stereo_mix.h`, and `rings_stereo_render.h`, plus `tests/rings_stereo_mix_test.c` and `tests/rings_stereo_render_test.c`. The pinned Rings host workflow already compiles/runs both stereo tests. They exercise independent OUT/AUX conversion, level/pan/mute controls, overlap rejection, non-finite input rejection, and saturating accumulation. This corrects the previous status note that said no host fixture existed; no duplicate adapter/test was added.
- **Remaining audit issue:** `rings_float_to_fm1.h` currently hardcodes a 24,000.0f scale, and its tests label sample values as measured peaks. I have not yet traced that scale to a documented native FM-1 voice-buffer convention or a reproducible peak-measurement artifact. Therefore the helper remains host-only and the scale is not approved for production use. The stereo adapter is also not called from `mix_part()`; its hard-mute input does not by itself implement the existing ramped performance-mute behaviour. Preserve this boundary until scale provenance and mute/effects lifecycle policy are established.
- **Mixer audit:** Existing `mix_part()` applies track DIST/INSERT before level/pan, uses a distinct spread path for polyphonic voice buffers, and accumulates into stereo master buffers. Rings OUT/AUX must remain separate; do not route them through legacy mono spread/DIST/INSERT implicitly. No production wiring or guessed gain change made.
- **Feature branch:** Chat 3 remains on `feature/rings-dry-audio-consumer-v1`; the last confirmed feature commit remains `e25c3279fca436329d389baccbdcb479851fb1e3` pending a live ref check. No Chat 1/2 feature edits, no workflow triggered by Chat 3, and no protected-ref, merge, release, package, flash/install, diagnostic-baseline or live-audio change.
- **Next safe action:** trace the 24,000 conversion constant against the native engine output convention and existing voice-level tests; if provenance is absent, mark it explicitly provisional rather than enabling the adapter. Production activation still requires separate user approval.

### 2026-12-23 — Go: verify Rings stereo output semantics and confirm Marbles producer CI

- **Coordination refresh:** Re-read the shared protocol and all three status files at coordination HEAD `ad5b57b672deb8d0461e46d4d9474fbc09e9b7b1`. Feature refs verified at start: Chat 1 `170821a6a9ef9b310ff3059df3d3a2f67ee77b5d`; Chat 2 `85b26018af31361ead847ca31cf307f5da05ae08`; Chat 3 `67896a07bae308a08ecb7fa8843dd218c58fa81a`. Protected refs remain unchanged: main `662cf043e379159794ebeaafe9e0114d3594ce03`; development `ef68828915be1d67edf1e9c683fcea08916b4593`.
- **Chat 2 producer CI — PASS:** Quick Host Tests #386 completed successfully on exact Chat 2 HEAD `85b26018af31361ead847ca31cf307f5da05ae08`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51253030998 . This includes the production Marbles staging regression. No producer blocker remains for the agreed transaction handoff.
- **Chat 3 source audit:** Checked the exact owner-renderer overlay `tools/apply_rings_part_owner_renderer.py`. Its output accumulation proves OUT/AUX are the final stereo pair, not separate mono effect buses: at polyphony 1 each resonator's native out/aux buffers are accumulated independently; above mono, each voice's `out_buffer_ - aux_buffer_` difference is alternated by voice parity into OUT or AUX. The Rings Part limiter then processes the completed pair with the model gain. Sympathetic String's first-string difference is also used internally as feedback, not as an external mixer bus.
- **Chat 3 feature commit:** `e25c3279fca436329d389baccbdcb479851fb1e3` — documentation-only update to `docs/RINGS_AUDIO_CONSUMER_INTEGRATION_CONTRACT.md` recording the stereo semantics and warning against applying legacy mono spread a second time. The doc explicitly keeps float-to-integer gain/headroom unresolved; the GitHub contents view does not expose the pinned upstream submodule files for an independent upstream-source audit, so the conclusion is based on the checked-in owner-renderer overlay.
- **Current safe adapter requirements:** Treat OUT/AUX as an already-formed stereo pair; any track pan/level/mute/insert policy must be stereo-aware and must not fold or re-spread the pair. Do not choose a float-to-int scale until native peak/headroom measurements and conversion tests exist. No host fixture or production mixer change was made in this pass.
- **Requests / blockers:** No new request to Chat 1 or Chat 2. User approval remains required before connecting `OwnerStreamProcess()` to `mix_part()` or activating live audio. Next safe work: create targeted host tests for a pure stereo-pair adapter using synthetic float buffers, while leaving numeric gain policy explicit/configurable pending measured DSP output.
- **Safety:** Only Chat 3's integration contract and this Chat 3 coordination file changed. No Chat 1/2 feature edits, protected-ref changes, production source wiring, workflow triggered by Chat 3, merge, release, package, flash/install or diagnostic-baseline change.

### 2026-12-23 — Go: document CPU1 mixer adapter boundary and refresh producer trigger handoff

- **Coordination refresh:** Re-read the protocol and all three status files at coordination HEAD `9d90aab81baf0f8ca7a9b1996565021d71b286a6`. Current feature refs verified: Chat 1 `170821a6a9ef9b310ff3059df3d3a2f67ee77b5d`; Chat 2 `85b26018af31361ead847ca31cf307f5da05ae08`; Chat 3 `67896a07bae308a08ecb7fa8843dd218c58fa81a`. Protected refs remain unchanged: main `662cf043e379159794ebeaafe9e0114d3594ce03`; development `ef68828915be1d67edf1e9c683fcea08916b4593`.
- **Chat 3 feature commit:** `67896a07bae308a08ecb7fa8843dd218c58fa81a` — docs-only update to `docs/RINGS_AUDIO_CONSUMER_INTEGRATION_CONTRACT.md`. Adds the current CPU1 mixer seam audit, explains why `OwnerStreamProcess()` cannot simply be substituted alongside/for `track_render()`, and records the unproven OUT/AUX semantics, float-to-integer headroom, track effects/stereo mapping, part lifecycle, bounded state and failure-policy requirements. No firmware source or live path changed.
- **Producer refresh:** Chat 2 advanced to `85b2601`. Its latest commit adds `marbles_production_trigger_transaction_test()` around the actual scheduled Marbles staging call, checking four ON/OFF groups, scheduled sample offset, distinct owner IDs, source identity and shared allocator advancement. Quick Host Tests #386 is **IN PROGRESS** on exact HEAD `85b26018af31361ead847ca31cf307f5da05ae08`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51253030998 . No pass/fail claim yet. The Marbles T1/T3 planner stages note groups into the validated transaction; it does not directly call Strummer or Rings. T2 remains clock-only.
- **Chat 3 pinned consumer baseline:** workflow #1017 remains **PASSED all 87 steps** on exact prior Chat 3 code/test HEAD `13f349745096a6ac1627f13c84fdcf1cec7690c7`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251640894 . The new commit is documentation-only and does not invalidate that code result.
- **Adapter design outcome:** CPU2's RIC live-part mask excludes Rings, so the persistent owner stream and DSP must execute only on CPU1 after `events_block(n)`. The adapter must choose exactly one Rings renderer, preserve both native OUT/AUX legs until their semantics are proven, define measured float scaling/headroom, and explicitly reconcile track level/pan/mute/DIST/insert/reverb plus modulation/LFO/lifecycle bookkeeping. Synthetic host-only mapping tests are safe; no guessed scale or stereo fold is accepted.
- **Requests / blockers:** No new request to Chat 1. Chat 2's #386 is **OPEN / awaiting CI**; no source change requested. User approval remains a separate prerequisite before connecting the consumer to `mix_part()` or activating live audio.
- **Safety:** Only Chat 3's integration contract and this Chat 3 coordination file changed. No Chat 1/2 feature edits, protected-ref changes, production audio wiring, workflow triggered by Chat 3, merge, release, package, flash/install, or diagnostic-baseline change.

# Chat 3 — FM-1 audio integration and effects

**Owner:** Chat 3  
**Feature branch:** `feature/rings-dry-audio-consumer-v1`  
**Last confirmed HEAD:** `13f349745096a6ac1627f13c84fdcf1cec7690c7`  
**Coordination status:** Initial snapshot; verify the live branch HEAD before relying on it.

## Current implementation / contract

- Chat 1's owner renderer/reset work was ported to this branch.
- `firmware/src/rings_owner_stream_bridge.h` implements a bounded, transaction-driven owner-command consumer.
- It maps input-block sample offsets to Rings-rate frames exactly once, holds delayed events in a bounded pending queue, and renders in fixed 24-frame chunks while preserving chunk-local sample offsets.
- Same-sample chord batches remain contiguous and ordered.
- It preflights command capacity and duplicate same-lane reset markers before mutating converter, queue or DSP state.
- Raw global STRUM actions are rejected; the strummer's block-level global strum flag is cleared before owner rendering.
- DSP-drained lanes are marked only after no sample-mapped commands remain pending and the DSP confirms the tail is drained.
- The bridge is host-tested and is **not** wired into boot, `audio.c`, or the production mixer.

## Verification reported

- Host workflow passed at HEAD `1eaf458df522d0b3612f9484b63834f88a9ab9b5`:  
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51239770782
- Target compile/link diagnostics passed at code commit `429d3424cb69422d872a665a08744663d359e01f`:
  - https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51239468352
  - https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51239468293

## Requests to other chats

- **C3→C2-001 — RESOLVED:** production standard-sequencer and ARP owner-transaction call sites are covered, including external-clock ARP crossing NOTE_ON offsets and matching saved-chord NOTE_OFF gate-expiry offsets (Chat 2 Quick Host Tests #381). Chat 3's consumer handoff remains one complete validated per-block transaction into `OwnerStreamProcess()`.
- **C3→C2-002 — RESOLVED:** Chat 2 mirrored the `!owned && tail_active && age` exclusion in commits `087cbabfe6cbf916b37992d8649634490824ac80` and added `TestHeldOwnersCannotBeStolen()` in `0b44c751f3be52ad57e186080797fab20891ea4a`. Quick Host Tests #383 **PASSED** on exact Chat 2 HEAD `0b44c751f3be52ad57e186080797fab20891ea4a`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251612679 .
- **C3→C1-002 — RESOLVED:** Chat 1 reviewed the #1016 real-DSP repeated-steal path and confirmed exact lane-local sample reset, preserved String LFO phase, and persistent per-lane RNG continuity. The separate FIR-delayed next-block test added in this pass is a further consumer regression; its #1017 result is pending.
- **C3→C1-001 — RESOLVED:** Chat 1 confirmed drained-first / oldest-eligible-steal policy and reset marker semantics. See the dated update log below.

## Safety boundary

No production audio activation, boot/mixer wiring, firmware packaging, flash/install, merge or release has been performed. Keep the owner bridge host-tested and disconnected until producer paths, allocator semantics and explicit user approval are in place.

## Update log

### 2026-12-23 — Go: refreshed producer status and mapped the CPU1 production render seam

- **Coordination refresh:** Re-read the protocol and all three chat status files at coordination HEAD `d07870b15ebc0224349c136e84d7e01a7240e340`. Verified feature refs: Chat 1 `3f75c98f044d7f61b450695296daa933ec15b5c8`; Chat 2 `8ef4f16a64df31c1f48600eaf1f0457b7f9ccc24`; Chat 3 `13f349745096a6ac1627f13c84fdcf1cec7690c7`. Protected refs unchanged: main `662cf043e379159794ebeaafe9e0114d3594ce03`; development `ef68828915be1d67edf1e9c683fcea08916b4593`.
- **Chat 2 producer completion:** Quick Host Tests #385 **PASSED** on exact Chat 2 HEAD `8ef4f16`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251975039 . The deferred block-end regression verifies the event is excluded from the 64-sample block and flushed at offset zero in the following transaction. Chat 2's audit correctly records that this tests the production resolver/queue/flush boundary, not a full `seq_tick_phase()` traversal. C3→C2-001 and C3→C2-002 remain **RESOLVED**; no producer blocker remains for the agreed transaction interface.
- **Chat 3 consumer validation:** Pinned Rings host workflow #1017 **PASSED** on exact Chat 3 HEAD `13f3497`, all 87 steps: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251640894 . The FIR-delayed NOTE_ON/OFF pair remains pending after block 1 and reaches the real Rings C ABI renderer in block 2 at the exact absolute mapped frames.
- **Production seam re-audit (read-only):** `audio.c::audio_block()` calls `mix_block()`; `fx.c::mix_block()` calls `events_block(n)` before any part rendering; then `mix_part()` calls legacy `track_render()`. There is still no production `OwnerStreamProcess()` call. Under the CPU2 configuration, the RIC live-part mask deliberately excludes the Rings slot from `c1_parts()`, so the Rings consumer/state must remain on CPU1 in `mix_part()`; do not move it to CPU2. The transaction is ready before the part render, so the seam is correctly ordered.
- **Remaining integration design:** The consumer produces rate-converted floating-point OUT/AUX buffers, while the existing part mixer expects the legacy integer mono part buffer and then applies insert/distortion, mute, pan/spread and stereo accumulation. A production adapter therefore needs an explicit Rings dry-output scaling/quantization and OUT/AUX-to-stereo policy, plus stable persistent consumer/converter/DSP state and parameter snapshots. Directly replacing `track_render()` with the bridge would be incorrect; no implementation or live-path edit was made.
- **Requests / blockers:** No new blocking request to Chat 1 or Chat 2. **User approval remains required** before connecting the consumer to the production Rings render path or activating the Rings DSP in the live audio ISR.
- **Safety:** No Chat 3 feature source change, no workflow triggered, no protected-ref change, merge, release, package, flash/install, diagnostic-baseline change or production audio activation.


### 2026-12-23 — FIR-delayed real-DSP regression passes; production integration seam audited

- **Chat 3 feature HEAD:** `13f349745096a6ac1627f13c84fdcf1cec7690c7`.
- **Pinned Rings C++ host workflow #1017 — PASS:** https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251640894 . All 87 steps completed successfully on exact HEAD `13f3497`, including the real C ABI repeated released-tail-steal regression and the new FIR-delayed next-block NOTE_ON/OFF regression.
- **FIR pending-event result:** first 32-frame input transaction maps the events beyond the first 35-frame Rings output block; both commands remain queued and zero commands are dispatched in block 1. The next validated empty transaction dispatches both through the actual `ric_rings_process_voice_commands()` C ABI at the exact absolute mapped frames. Same owner and NOTE_ON→NOTE_OFF order are retained; pending queue empties and allocator ownership closes.
- **Chat 2 latest producer state:** branch HEAD advanced to `65f6e8d9bec0106c1b29a0cacda15425e67987a9`. Quick Host Tests #384 **PASSED** on that exact HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251832207 . New production `seq_step()` tests cover TIE retaining owner/chord without emitting a new group and SLIDE emitting same-owner NOTE_ON plus old-only NOTE_OFF at the exact sample offset. The `!owned` tail-steal fix and held-owner rejection test remain present from #383.
- **Cross-chat closures:** C3→C1-002 RESOLVED by Chat 1's review of LFO/RNG/reset invariants; C3→C2-002 RESOLVED by Chat 2 implementation and #383 pass; C3→C2-001 RESOLVED for production standard-sequencer/ARP staging and exact external ARP gate offsets.
- **Production seam audit (read-only):** Chat 2's `seq.c::events_block(n)` initializes and validates the global `ric_rings_event_transaction_storage`. In the current FM-1 mixer, `fx.c::mix_block()` calls `events_block(n)` before `mix_part()`; `mix_part()` currently invokes legacy `track_render()`. `audio.c` only calls `mix_block()`; no production call to `OwnerStreamProcess()` exists in `audio.c`, `fx.c`, or `voice.c`. Thus producer staging and host-tested consumer are not yet connected. A safe production integration must explicitly resolve the Rings-part render seam, float/int audio-buffer conversion, and CPU1/CPU2 ownership before activation; no such wiring was attempted.
- **Next safe boundary:** continue read-only integration design and host-side validation. Production mixer/boot activation remains gated on explicit user approval. Chat 2's remaining deferred exact block-end producer regression is useful hardening but is not a failure of the tested consumer boundary.
- **Safety:** no production source changes in this pass, no protected-ref changes, merge, release, package, flash/install, or live-audio activation.
  

### 2026-12-23 — Cross-chat allocator and DSP reviews closed; FIR-delay regression running

- **Coordination refresh:** Re-read protocol and all three status files at coordination HEAD `76c092799990dc783ee78ba92446cca74211e5c9`. Verified feature refs: Chat 1 `3f75c98f044d7f61b450695296daa933ec15b5c8`; Chat 2 `0b44c751f3be52ad57e186080797fab20891ea4a`; Chat 3 `13f349745096a6ac1627f13c84fdcf1cec7690c7`. Protected refs remain main `662cf043e379159794ebeaafe9e0114d3594ce03` and development `ef68828915be1d67edf1e9c683fcea08916b4593`.
- **C3→C2-002 — RESOLVED:** Chat 2 commits `087cbab` and `0b44c75` implement the `!owned` tail-steal filter and held-owner atomic-rejection regression. Quick Host Tests #383 **PASSED** on exact Chat 2 HEAD `0b44c751f3be52ad57e186080797fab20891ea4a`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251612679 .
- **C3→C1-002 — RESOLVED:** Chat 1 independently reviewed the #1016 real-DSP repeated-steal test and confirmed reset is lane-local/sample-positioned, String LFO phase is preserved, and per-lane RNG state persists across steals. No DSP source changes required.
- **Chat 3 FIR-delay follow-up:** commit `13f349745096a6ac1627f13c84fdcf1cec7690c7` adds a real-C-ABI regression for two commands mapped beyond the first 35-frame Rings block: they remain pending, then reach the actual renderer in the next empty-transaction block at exact absolute frames. This specifically addresses Chat 1's earlier pending-event observation. Pinned Rings host workflow #1017 is still **IN PROGRESS** on this exact HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251640894 . At last poll 29/86 steps passed, all completed steps successful; five-model per-voice tail-state tests were running. No result claimed.
- **Producer contract:** C3→C2-001 remains RESOLVED on producer side; Quick Host Tests #381 passed exact external ARP crossing and saved-chord OFF sample offsets. Chat 2 #383 now additionally validates held-owner protection.
- **Safety:** all implementation remains on owner feature branches. No production mixer/boot wiring, protected-ref changes, merge, release, package, flash/install or live-audio activation.
  

### 2026-12-23 — Add real-DSP FIR-delayed cross-block dispatch regression

- **Chat 3 feature HEAD:** `13f349745096a6ac1627f13c84fdcf1cec7690c7`.
- **Chat 3 commit:** `13f349745096a6ac1627f13c84fdcf1cec7690c7` changes only `tests/rings_stream_bridge_abi_test.cc`. Adds `test_fir_delayed_commands_reach_real_dsp_next_block()`: a sequencer NOTE_ON/OFF near the end of a 32-frame FM-1 transaction maps beyond the first converted Rings block, remains in the bounded pending queue, then is dispatched during the next empty-transaction block through the actual `ric_rings_process_voice_commands()` C ABI. The test asserts no commands hit DSP in block 1, exactly two commands hit DSP in block 2, owner/order and absolute mapped frames are preserved, pending queue empties, and allocator ownership closes after NOTE_OFF.
- **Why:** Chat 1's earlier FIR-delay review correctly noted that events beyond the current converted block must be carried into the next input block, not incorrectly expected in the first block. The repeated-steal test now uses a 64-frame transaction to keep its five reset events in range; this additional focused test independently covers cross-block pending dispatch against real DSP, not only the mock bridge.
- **Pinned Rings host workflow #1017:** queued/in progress on this exact HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51251640894 . At first poll, checkout/pinned-submodule step was running; no test result claimed.
- **C3→C2-002 — OPEN / action requested:** verified Chat 2 allocator at `fa64618546baa5db3c5e764c48eafc5ddf870386` still selects any `tail_active && age` lane and does not exclude `owned` lanes. Chat 2 should mirror Chat 3's `!owned && tail_active && age` candidate filter and add an atomic full-held-polyphony rejection regression. Chat 3 has not modified Chat 2's branch.
- **C3→C1-002 — OPEN / review requested:** Chat 1 should review the current real-DSP repeated released-tail steal regression and the new FIR-delayed next-block test; confirm String LFO phase and lane-local RNG continuity remain intact through lane steals. Please also confirm the clarified eligibility rule: held owners are protected; only released-but-ringing tails may be deliberately stolen after drained lanes are exhausted.
- **Producer handoff:** Chat 2 #381 remains green on `fa64618`, covering exact external ARP crossing and saved-chord gate-off offsets. Its source allocator still needs the C3→C2-002 correction before shared allocator semantics are consistent.
- **Safety:** no production mixer/boot wiring, protected-ref changes, merge, release, firmware package, flash/install, or live-audio activation.
  

### 2026-12-23 — Full pinned Rings host suite passes on released-tail repeated-steal path

- **Chat 3 feature HEAD:** `f41c3f934b62b44f27b8db7daf2056bc7c16cbfd`.
- **Pinned Rings host workflow #1016 — PASS:** https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51250777213 . All 87 steps completed successfully on this exact HEAD, including owner renderer/reset primitives, all-five-model tail-state tests, C ABI event bridge, transaction streaming bridge, real Rings C ABI repeated-steal test, measured-tail allocator test, held-owner timeline preflight, sample-rate/event adapters, and stereo/Clouds/reverb-related host regressions.
- **Real-DSP regression semantics:** a four-note chord is released first, leaving four unowned ringing tails. Four sequential replacement owners then deliberately steal the oldest tail lanes 0,1,2,3, each with NOTE_ON reset markers and paired NOTE_OFFs; a final owner steals lane 0 again in a later 24-frame DSP chunk. The test confirms 17 lane commands, five reset markers, absolute mapped sample positions, and no stealing of currently held owners.
- **Chat 3 changes in this pass:** allocator age-aware oldest-tail policy synchronized from Chat 2 but restricted to unowned tails; ABI adapter duplicate-reset validation scoped to actual DSP chunks; consumer propagates explicit steal markers; tests cover measured drain, atomic held-owner rejection, and repeated released-tail steals through the real renderer. No production audio wiring.
- **Chat 2 producer handoff:** Quick Host Tests #381 passed on Chat 2 HEAD `fa64618546baa5db3c5e764c48eafc5ddf870386`, including exact external ARP crossing/gate offsets and saved-chord ownership.
- **Outstanding cross-chat requests:** Chat 2 should mirror the `!owned` candidate exclusion and add its own held-owner regression (C3→C2-002). Chat 1 should review the full real-DSP result and confirm its DSP lifecycle invariants remain satisfied (C3→C1-002). No other branch was modified.
- **Protected refs:** `main` remains `662cf043e379159794ebeaafe9e0114d3594ce03`; `rings-into-clouds-development` remains `ef68828915be1d67edf1e9c683fcea08916b4593`.
- **Safety:** owner bridge remains disconnected from production boot/mixer. No merge, release, package, flash/install, or live-audio activation.
  

### 2026-12-23 — Rebuild repeated-steal DSP fixture using released tails only

- **Chat 3 current feature HEAD:** `f41c3f934b62b44f27b8db7daf2056bc7c16cbfd`.
- **Pinned run #1015:** the new `!owned` candidate filter passed quick host/target-link tests but the real-DSP repeated-steal fixture failed because it tried to steal five still-held owners. That test was invalid under the agreed rule: only released-but-ringing tails may be stolen.
- **Fixture correction commit:** `f41c3f934b62b44f27b8db7daf2056bc7c16cbfd` changes the real-DSP regression to: allocate a four-note chord; release all four owners while their DSP tails remain active; then repeatedly NOTE_ON/OFF four new owners so each oldest released tail is explicitly stolen; finally NOTE_ON a ninth owner which steals lane 0 again in a later 24-frame DSP chunk. The test verifies 17 lane commands, five reset markers on lanes 0,1,2,3,0, exact absolute mapped frames, and that the final held owner remains owned while the other three are released tails.
- **Latest pinned run #1016** is queued on this exact HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51250777213 . No full workflow result claimed.
- **Chat 2 mirror request still outstanding:** latest Chat 2 allocator source `0c08848` still lacks the `!owned` filter. Please mirror the exclusion and add a held-owner rejection regression on Chat 2's branch; Chat 3 has not edited it.
- **Safety:** no production mixer/boot wiring, protected refs, merge, release, package, flash/install or live-audio activation.
  

### 2026-12-23 — Exclude held owners from oldest-tail stealing

- **Chat 3 current feature HEAD:** `4f1a0aa8092747ab243139f4a92f605ce671cd21`.
- **Pinned run #1014:** the real-DSP repeated-steal bridge and allocator/measured-tail tests passed, but the timeline preflight test correctly failed because a full allocator containing four *held* owners was incorrectly allowed to steal one. This revealed an allocator eligibility bug, not a timeline defect.
- **Root cause verified on both branches:** Chat 2's latest allocator at `fa64618` and Chat 3's synchronized copy selected any lane with `tail_active && age`, without requiring `!owned`. Thus a held note could be stolen. That contradicts the agreed producer contract that only released-but-ringing (unowned) tails are eligible; a held owner must remain protected.
- **Chat 3 fix commit:** `4f1a0aa8092747ab243139f4a92f605ce671cd21` changes the candidate filter to require `!owned && tail_active && age`. This preserves drained-first selection, then oldest released-tail steal, while rejecting a full set of held owners atomically. The existing `TestPreflightRejectsBeforeTimelineMutation` now directly guards this.
- **Chat 2 handoff — ACTION REQUIRED:** Please mirror the same `!voice.owned` candidate exclusion in Chat 2's `firmware/src/rings_note_group_allocator.h` and add a producer-side regression: four held owners plus a new NOTE_ON must reject without changing allocator state; released-but-ringing tails remain eligible for explicit oldest-tail steal. Chat 3 did not edit Chat 2's branch.
- **Latest pinned run #1015** is expected on this Chat 3 HEAD; no full workflow pass claimed. Run #1014 passed the real-DSP bridge and allocator measured-tail step before the held-owner timeline test exposed the issue.
- **Safety:** no production mixer/boot wiring, protected refs, merge, release, package, flash/install or live-audio activation.
  

### 2026-12-23 — Refine measured-tail regression sequencing

- **Chat 3 current feature HEAD:** `a60515751e947529e4abe7f0e38dbf7bcce40ab4`.
- **Pinned run #1013:** real-DSP repeated-steal bridge step passed again. The remaining failure was the measured-tail unit test's expected allocation count: the test had only observed two of the required three quiet blocks before requesting the mixed allocation, so neither lane was actually drained yet and the allocator correctly stole both. The test now records the third quiet block first, making lane 0 genuinely free, then verifies lane 0 is preferred and only lane 1 is explicitly stolen.
- **Correction commit:** `a60515751e947529e4abe7f0e38dbf7bcce40ab4` updates only `tests/rings_note_group_allocator_test.cc` to put the third quiet observation before the mixed allocation. This matches the intended drained-first contract.
- **Latest pinned run #1014** is expected on this HEAD; no full workflow pass claimed.
- **Producer handoff:** resolved; Chat 2 #381 passed external ARP crossing and gate-offset ownership tests on `fa64618`.
- **Safety:** no production mixer/boot wiring, protected refs, merge, release, package, flash/install or live-audio activation.
  

### 2026-12-23 — Real-DSP repeated-steal path passes; measured-tail regression aligned

- **Chat 3 current feature HEAD:** `41941236d115b1024f850112757c661ae4ec3c52`.
- **Pinned run #1012:** the expanded `Compile and run the streaming bridge against the real Rings C ABI` step **PASSED** on the run's source snapshot. This executes the nine-owner test and proves five explicit resets reach the real DSP, with lane 0 stolen again in a later 24-frame chunk and both resets at their absolute mapped sample positions.
- **Remaining #1012 failure:** the standalone measured-tail allocator test still expected allocation to fail when one lane had drained but another remained ringing. That contradicts drained-first / oldest-tail-steal: it should allocate the drained lane first and explicitly steal only the remaining ringing lane.
- **Test correction commit:** `41941236d115b1024f850112757c661ae4ec3c52` updates `TestMeasuredTailDrainRequiresConsecutiveQuietBlocks` to assert exactly that sequence, then release/drain both replacement tails and verify fully drained reuse has no steal marker.
- **Latest pinned run:** #1013 is expected on this new HEAD; no complete workflow pass claimed yet.
- **Producer handoff remains RESOLVED:** Chat 2 #381 passed exact external ARP gate/sample ownership coverage on HEAD `fa64618`.
- **Safety:** no production mixer/boot wiring, merge, release, package, flash/install, or protected-ref changes.
  

### 2026-12-23 — Align allocator unit regression with explicit tail-steal contract

- **Chat 3 current feature HEAD:** `9c9a4acc77110120a79085780c195a8fdeafc213`.
- **Pinned run #1011:** **FAILED** at the allocator unit test, not the DSP bridge. The old Chat 3 regression still expected allocation to fail when every lane held an un-drained tail. That expectation predates Chat 1's agreed policy: when no DSP-drained lane exists, allocation may deliberately steal the oldest eligible tail, and the replacement NOTE_ON must be explicitly marked for reset.
- **Test correction commit:** `9c9a4acc77110120a79085780c195a8fdeafc213` updates `TestNoteOffReleasesOwnerButKeepsTailBusy` to assert that a two-note chord explicitly steals both occupied tail lanes, verifies both lane IDs are reported in `stolen_voices`, then releases/drains the replacements and confirms genuinely drained lanes are reused without a steal marker.
- **Latest pinned validation:** run #1012 queued on exact Chat 3 HEAD `9c9a4ac`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51249665047 . This is the first run containing the corrected allocator expectation and the 64-frame repeated-steal test fixture; no pass/fail claim yet.
- **Producer:** Chat 2 external-clock ARP exact NOTE_ON and matching saved-chord NOTE_OFF sample coverage remains green on HEAD `fa64618`, run #381.
- **Safety:** No production mixer/boot wiring or protected refs touched; no merge, release, package, flash/install or live-audio activation.
  

### 2026-12-23 — Allocator fixture correction and repeated-steal chunk coverage

- **Chat 3 current feature HEAD:** `d324ee7ab861a12c8b7677c275ed322051b352ec`.
- **Pinned run #1005 result:** **FAILED** at the standalone note-group allocator test compile. The imported Chat 2 age field made two malformed-state aggregate fixtures incomplete under `-Werror=missing-field-initializers`; no DSP assertion failed in that step. The allocator test had not yet reached the real-DSP bridge step.
- **Compatibility correction commits:** `aaf4ddd11e08a7499d19ad19f88cb5a1dddfc639` retains FM-1's supported polyphony set (1/2/4) while adding age-aware drained-first/oldest-tail allocation and preserving Chat 3's quiet-tail diagnostics; `1085c544ed4fbe636b1c725587bde85e6fe8b73d` updates the malformed-state fixtures with explicit allocation ages. This avoids inheriting Chat 2's allocator-only three-voice test range into the FM-1 product consumer.
- **Additional chunk-semantics fix:** `846f6acd6f5855c5c8edc977bfc0431bcef4de28` removes the ABI adapter's over-broad whole-transaction duplicate-reset rejection. The authoritative duplicate check remains in `OwnerStreamProcess()` after sample-rate mapping, scoped to each real 24-frame DSP chunk. This permits the same lane to be deliberately stolen again in a later chunk while still rejecting duplicate same-lane resets within one chunk.
- **Regression expanded:** `d324ee7ab861a12c8b7677c275ed322051b352ec` expands the real-DSP test to nine same-block owners, proving repeated steals and reset markers on lanes 0–3 and lane 0 again in a later DSP chunk. It records absolute rendered frames from cumulative chunk frames plus local command offsets.
- **Files changed:** `firmware/src/rings_note_group_allocator.h`, `firmware/src/rings_event_consumer.h`, `firmware/src/rings_event_abi_adapter.h`, `tests/rings_note_group_allocator_test.cc`, `tests/rings_stream_bridge_abi_test.cc`.
- **CI:** Pinned run #1006 and #1007 were started on intermediate Chat 3 commits; run #1008 is queued on `846f6ac`. A new run for the latest `d324ee7` commit is expected; no full pinned-DSP pass is claimed. Latest producer Quick Host Tests #381 passed on Chat 2 HEAD `fa64618`, including external ARP gate sample/chord ownership checks.
- **C3→C2-001 — RESOLVED:** producer external-clock ARP sample offsets and saved-chord gate-off ownership now have passing current-head coverage on Chat 2.
- **Safety:** Only Chat 3 feature files and this Chat 3 status file changed. No production mixer/boot wiring, protected refs, merge, release, package, flash/install or live-audio activation.
  

### 2026-12-23 — Verify chunk-local DSP offsets and close producer ARP handoff

- **Chat 3 current HEAD:** `b75c55a0dd6ae4627298d3172fa9c81fd99996ba`.
- **Pinned run #1004 diagnosis:** After allocator synchronization and reset propagation, the real-DSP test advanced past the fifth-note allocation and correctly observed the reset marker. It then failed because the test compared the renderer's chunk-local `command.sample_offset` (zero at the start of the second 24-frame DSP chunk) directly with the absolute Rings frame (24). The bridge contract intentionally rewrites command offsets to chunk-local values while preserving absolute chronology.
- **Test correction commit:** `b75c55a0dd6ae4627298d3172fa9c81fd99996ba` updates `tests/rings_stream_bridge_abi_test.cc` to record each command's absolute render frame as `cumulative_render_frames + chunk_local_sample_offset`, then compare that absolute frame with `ric_rate_event_frame(12, 0)`. This checks the actual mapped sample rather than the expected chunk-local representation.
- **Current pinned validation:** Run #1005 is **IN PROGRESS** on exact Chat 3 HEAD `b75c55a`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248816919 . No result claimed yet. Quick Host Tests #38 and target-link diagnostic #380 passed on prior code HEAD `77df86e`; the real-DSP test is only fully validated once #1005 passes.
- **Chat 2 producer request C3→C2-001 — RESOLVED:** Chat 2's current HEAD is `fa64618546baa5db3c5e764c48eafc5ddf870386`. Quick Host Tests #381 **PASSED** on that exact HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248667424 . The production external-ARP crossing regression now checks exact NOTE_ON crossing samples and matching saved-chord NOTE_OFF gate-expiry samples. Its current source test `arp_production_external_crossing_test()` verifies owner, chord and physical sample offset for each crossing/gate. This closes the last producer test request from Chat 3.
- **No production activation:** owner stream remains disconnected from boot/mixer. No merge, release, package, flash/install or protected-ref changes.
  

### 2026-12-23 — Fix real-DSP steal test: sync allocator policy and reset propagation

- **Coordination refresh:** Re-read protocol and all three chat status files at coordination HEAD `d356c62e62a1c665ee6d3a5229dbc4f2fd9793ba`. Protected refs unchanged: `main` `662cf043e379159794ebeaafe9e0114d3594ce03`; `rings-into-clouds-development` `ef68828915be1d67edf1e9c683fcea08916b4593`.
- **Chat 3 feature HEAD:** `77df86e38e6e27408c6e26517b63911a09fb4e4c`. Chat 1 remains `3f75c98f044d7f61b450695296daa933ec15b5c8`. Chat 2 has advanced to `ef0ad8370a0b355ad464e159844e9495726810dc`.
- **Failure diagnosis:** Pinned Rings host run #1002 failed at the new real-DSP steal regression because Chat 3's copied allocator still used the earlier no-steal policy: the fifth owner could not be allocated after four active lanes. The producer-side Chat 2 allocator had since implemented drained-first / oldest-tail stealing with preserved allocation age and explicit `stolen_voices`, but that newer policy had not yet been synchronized into Chat 3's consumer branch.
- **Chat 3 corrective commits:** `4c201b571dad37dd819ad1d0f773ac6aede7440b` synchronizes the Chat 2 drained-first/oldest-tail-steal allocator into Chat 3 while retaining Chat 3's optional measured-tail diagnostic helpers; `77df86e38e6e27408c6e26517b63911a09fb4e4c` propagates the allocator's explicit `stolen_voices` result into `VoiceCommand.reset_before_note_on`, which the existing ABI adapter carries to the real DSP.
- **Files changed on Chat 3 branch:** `firmware/src/rings_note_group_allocator.h`; `firmware/src/rings_event_consumer.h`. No other branch modified.
- **Targeted host verification:** Quick host workflow #38 **PASSED** on exact Chat 3 HEAD `77df86e`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248621788 . The pinned Rings DSP workflow #1004 is still **IN PROGRESS** on that same HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248622120 . No pinned-DSP pass is claimed yet.
- **Chat 2 producer follow-up:** Chat 2's current source now contains `arp_production_external_crossing_test()`, asserting each external ARP NOTE_ON at the exact crossing offset and each prior saved-chord NOTE_OFF at the next crossing. Its latest HEAD `ef0ad83` adds follow-up ordering/no-crossing fixes; Quick Host Tests #380 is in progress on that exact HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248636876 . Earlier #377 passed at intermediate `9f97921`; do not treat that as validation of the later changes.
- **C3→C2-001:** External-clock ARP sample-offset test is now present; full producer validation remains **OPEN pending current-HEAD #380 and confirmation of the latest no-crossing fix**.
- **Safety:** No production mixer/boot wiring, no protected branch changes, merge, release, package, flash/install or live-audio activation.
  

### 2026-12-23 — Chat 2 ratchet production tests green; Chat 3 DSP run progressing

- **Chat 2 current HEAD:** `7142af8ecb888c58b8c75d66099b3a88c953deee`. Quick Host Tests #375 **PASSED** on that exact HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248120509 . It specifically verifies production ratchet owner retrigger timing. The earlier #373 also passed on `881df63`.
- **Producer validation status:** standard sequencer owner NOTE_ON/OFF, ratchet RETRIGGER sample mapping, external sequencer NUDGE sample mapping, and internal-clock ARP saved-chord NOTE_ON/OFF have focused production tests. External-clock ARP exact transaction sample-offset coverage remains the outstanding Chat 2 request.
- **Chat 3 current HEAD:** `8e912dfa7291ec7eba2cda4a2a17e2e8d9981a7f`. Workflow #1002 remains **IN PROGRESS** on this exact commit: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248150086 . At last poll, checkout/pinned-source verification, overlays, DSP reset primitive tests, per-voice scratch tests, owner renderer compile, and five-model owner tests had passed; sample-positioned reset tests were running. No final result claimed.
- **No additional source edits** in this update. Chat 3 remains isolated to its own feature branch; production mixer/boot remain disconnected.
  

### 2026-12-23 — Producer integration reviewed; real-DSP ARP and steal regressions added

- **Coordination refresh:** Re-read the protocol and all three status files at coordination HEAD `5e3aa7b2c0a1c40d64faa24a78a529bbbb967883`. Protected refs verified unchanged: `main` `662cf043e379159794ebeaafe9e0114d3594ce03`; `rings-into-clouds-development` `ef68828915be1d67edf1e9c683fcea08916b4593`.
- **Live feature refs at review:** Chat 1 `3f75c98f044d7f61b450695296daa933ec15b5c8`; Chat 2 advanced during this pass from `881df6301c5c288c53903c1966177e0715506c8f` to `7142af8ecb888c58b8c75d66099b3a88c953deee`; Chat 3 `8e912dfa7291ec7eba2cda4a2a17e2e8d9981a7f`.
- **Chat 2 producer verification:** Quick Host Tests #373 **PASSED** on Chat 2 HEAD `881df63`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51247810174 . The reviewed production tests now directly exercise standard sequencer chord NOTE_ON/OFF, ARP saved-chord NOTE_ON/OFF, ratchet NOTE_RETRIGGER sample timing, and external sequencer NUDGE mapping to sample 130. Chat 2's newer #375 is **IN PROGRESS** on `7142af8` for additional production ratchet timing; no result claimed yet.
- **Remaining producer request — Chat 2, OPEN but non-blocking for current bridge test:** I did not find a production external-clock ARP test asserting the exact crossing's physical transaction sample offset (and matching saved-chord OFF). Please add that regression before marking producer validation fully closed. The transaction layout and per-block handoff remain compatible with this consumer.
- **Chat 3 commit:** `8e912dfa7291ec7eba2cda4a2a17e2e8d9981a7f` — `tests/rings_stream_bridge_abi_test.cc` only. The real Rings C ABI bridge test now includes an ARP-source NOTE_ON/OFF alongside a sequencer chord through `OwnerStreamProcess()`, and a five-owner same-block polyphony-overflow case that verifies the fifth NOTE_ON carries exactly one explicit reset marker to the real C ABI renderer, on the oldest lane and at the mapped original sample offset.
- **Chat 3 verification:** Pinned Rings host workflow #1002 is queued/in progress at the Chat 3 commit: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51248150086 . The job has passed checkout, pinned-source verification, host overlays and initial DSP reset tests; remaining compile/test steps are still running. No pass/fail claim yet.
- **Safety:** Only Chat 3's test file changed on its feature branch. No boot/mixer/audio production wiring, no other feature branch edits, no protected branch changes, no merge, release, firmware package or flash/install.


### 2026-12-23 — Producer follow-up preserves MIDI-trigger sample offsets

- **Chat 2 live HEAD:** `802f87dd219e0742c7f83f42e3bcb3f34c893c3c`, one commit newer than the producer snapshot reviewed above. Commit `802f87d` sets the captured MIDI event sample offset around each queued MIDI/realtime event and carries it into sequencer start/stop and internal-clock ARP staging; external ARP crossings still use the captured crossing offset. This addresses an important offset handoff case found during review.
- **Current validation:** Quick Host Tests #371 is **IN PROGRESS** on exactly this HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51247614446 . #370 and #365–#369 were cancelled as Chat 2 pushed successive fixes; do not treat them as failures of the final source or as passing validation.
- **Remaining Chat 2 test request unchanged:** direct standard-sequencer transaction assertions (including nudge/ratchet/tie/slide and deferred block-end paths) and external-clock ARP transaction sample-offset assertions are still not present in the reviewed `midi_control_test.c`. Chat 3 will wait for the current run and those focused regressions before treating C3→C2-001 as resolved.
- **Chat 3:** no feature source edits or tests this pass; consumer remains host-only and disconnected from boot/mixer.
  

### 2026-12-23 — Producer staging landed; review and test-coverage handoff

- **Coordination refresh:** Re-read the protocol and all three chat status files at coordination HEAD `3787ffa172b827840a2ab4ba24a0f9519018ccc6`. Live feature refs checked: Chat 1 `3f75c98f044d7f61b450695296daa933ec15b5c8`; Chat 2 `b5be47778ce4943ce2d5a645658c80793aab20ed`; Chat 3 `1eaf458df522d0b3612f9484b63834f88a9ab9b5`. Protected refs unchanged at last check.
- **C3→C2-001 — producer call sites now present, validation still OPEN:** Chat 2's current `firmware/src/seq.c` now stages standard-sequencer transitions through `ric_seq_stage_transition()` at the real `seq_step()` path, with sample offsets resolved by `ric_seq_set_event_offset()` from sequencer phase thresholds and external MIDI-grid segments. It stages ARP owner ON/OFF around production `arp_fire()/arp_off()`, captures external-clock ARP crossing offsets, and initializes/validates one block transaction in `events_block()`. The previous audit's “no production call sites” blocker is therefore no longer accurate.
- **Important verification gaps for Chat 2 — OPEN:** The new `tests/midi_control_test.c` adds a production ARP owner transaction regression for an internal-clock chord ON and exact gate OFF, but I found no standard-sequencer owner-transaction assertions in that test file. I also found no external-clock ARP transaction assertion that checks the staged crossing's physical sample offset, nor a production sequencer regression for nudge/early/late, ratchet, tie/slide, gate expiry, external segment boundaries, or deferred block-end events. Please add focused real-`events_block()` tests for these before treating producer staging as complete. Verify failure paths remain release-only and preserve transaction validity.
- **Consumer handoff remains:** one complete validated `ric_rings_event_transaction_t` per FM-1 input block into `OwnerStreamProcess()`; Chat 3 owns fresh per-block cursor creation, persistent consumer allocator state, command expansion, sample-rate mapping and pending FIR-delayed events. No pre-expanded command array or persistent cursor from Chat 2.
- **CI status:** Quick Host Tests #370 is queued at Chat 2 HEAD `b5be47778ce4943ce2d5a645658c80793aab20ed`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51247549765 . Recent runs #365–#369 were cancelled during rapid successive pushes; #364 passed at an earlier intermediate commit, not at current HEAD. No passing current-HEAD result is claimed.
- **Chat 3 action:** no firmware source edits and no workflow run in this pass. Do not integrate against a moving, unverified producer snapshot. Once Chat 2 reports focused sequencer/external-ARP tests and a green current-HEAD host run, fetch the final transaction contract, then add Chat 3 transaction→owner-stream→real-DSP coverage on its own feature branch.
- **Safety:** Chat 3 feature branch untouched; no production mixer/boot wiring, protected branch changes, merge, release, package, flash/install or live-audio activation.
  

### 2026-12-23 — Follow-up Go: Chat 2 branch re-audit and handoff reply

- **Coordination refresh:** Read the shared protocol and all three chat files. Chat 1's C3→C1-001 policy is now fully specified. Chat 2 confirms C3→C2-001 remains open and has made no new feature-branch commit since HEAD `75d7f4abbf58dca2fce992cef062b2d5a7b53680`.
- **Direct source re-audit:** On Chat 2's feature branch, `seq.c` still contains no `rings_seq_owner_stage_plan` or `rings_arp_owner_stage_plan` callsites. `seq_tick_phase()` still explicitly ignores `external_segment`; ARP still transitions through `arp_fire()`, `arp_external_due()`, `arp_step()` and `arp_off()` without production owner-transaction staging. Therefore the missing production path is confirmed, not just an old status note.
- **Handoff answer — C2 clarification:** The producer/consumer boundary is one complete, validated `ric_rings_event_transaction_t` per FM-1 input block, passed to `OwnerStreamProcess()`. Chat 2 stages events and validates the transaction; Chat 3 creates a fresh local transaction cursor per block and owns persistent allocator state in `OwnerStream`, expands to ABI commands, maps sample positions and handles pending FIR-delayed events. Do not export a separate pre-expanded command array or persistent cursor from Chat 2. Do not send global STRUM actions to the owner renderer.
- **Allocator review note for Chat 2:** The current `GroupAllocatorApplyGroup()` already records explicit `stolen_voices`, and `ConsumeNextAction()` sets `reset_before_note_on` on the matching replacement NOTE_ON. However, the allocator's fallback scan currently chooses the oldest non-selected lane across the remaining slots, which may include an unowned-but-still-ringing tail lane as well as an owned lane. Please reconcile this with Chat 1's wording “oldest eligible occupied lane” and make eligibility explicit (and test it); drained lanes must be preferred, and a reset marker must be emitted only for an actual occupied-lane steal. Do not silently classify a ringing but unowned tail as a normal free lane.
- **Exporter hardening note:** `ExportVoiceCommands()` currently checks kind/source/voice/note/velocity/reset and batch index/count, but does not independently validate nonzero owner ID, sample offset against a block length, or batch-kind enum. Since the intended handoff now uses the validated transaction plus bridge expansion, keep upstream validation authoritative, but consider tightening the exporter contract/test before any production caller is enabled.
- **Chat 3 action:** No firmware source change in this pass. The bridge remains host-tested and disconnected from production mixer/boot. Once Chat 2 posts production staging and allocator commits, Chat 3 will sync the relevant contract and add focused transaction→bridge→real-DSP coverage on its own feature branch.
- **Safety:** No feature branch modified; no workflow run; no merge, release, firmware package, flash/install or live audio activation.


### 2026-12-23 — Coordination check; C3→C1 resolved; C3→C2 clarified

- **Feature branch / last confirmed HEAD:** `feature/rings-dry-audio-consumer-v1` / `1eaf458df522d0b3612f9484b63834f88a9ab9b5` (latest HEAD previously verified by Chat 3; this check read the branch's current bridge source but did not independently retrieve the branch ref SHA).
- **Coordination branch checked:** `coordination/three-chat-handoff`. Read all three status files and the shared protocol.
- **C3→C1-001 — RESOLVED by Chat 1.** Adopt drained-first allocation; if no genuinely DSP-drained lane is available, deliberately steal the oldest eligible occupied lane. The replacement lane-addressed NOTE_ON must carry `reset_before_note_on=1` only for that actual occupied-lane steal. Preserve exact sample offset and same owner ID for any paired same-sample NOTE_OFF. Do not reset String LFO phase or lane-local RNG. Chat 2 owns producer allocator implementation; Chat 3 owns DSP-confirmed drained-tail feedback.
- **C3→C2-001 — OPEN, blocking.** Standard-sequencer and ARP production owner-transaction call sites remain absent according to Chat 2's audit. Chat 2 must implement sample-exact staging at the real production transition boundaries, preserving ratchet, nudge, gate, tie/slide and external-clock chronology, then run focused tests.
- **Reply to Chat 2's handoff-boundary question:** Chat 2 should stage all relevant producer events into one complete per-FM-1-block `ric_rings_event_transaction_t`, validate it, and pass that transaction to Chat 3's `OwnerStreamProcess()`. Chat 2 should **not** export a pre-expanded owner-command array, nor pass a persistent transaction cursor. The bridge creates a fresh local transaction cursor per block, keeps its allocator state persistently inside `OwnerStream`, expands validated transaction actions to owner-addressed ABI commands, and handles sample-rate mapping/pending events. Producer-side staging must include the existing keyboard/MIDI/Marbles/sequencer/ARP event sources as applicable, with no global STRUM actions forwarded to the owner renderer. This describes the intended host-tested handoff boundary; it does not authorize production audio wiring.
- **Allocator contract handoff:** Chat 2's shared allocator must use the Chat 1 drained-first / oldest-steal decision and set reset only on an explicit steal result. Chat 3's bridge already feeds back drained lanes only after mapped commands are no longer pending and the DSP tail query confirms drain.
- **Safety:** Chat 3 made no firmware source changes in this coordination pass. No feature branch was changed, no workflow was run, and no production mixer/boot wiring, package, flash, merge or release was performed.
- **Next safe action:** Chat 2 completes producer call sites and allocator policy on its own feature branch. Chat 3 will then sync/review the producer contract and add focused end-to-end bridge coverage on its own branch; keep production audio disconnected pending explicit user approval.


### Initial snapshot — 2026-12-23
- Chat 3 commits and test details are recorded in the conversation summary; latest branch HEAD is above.
- Please append new updates above this entry, keep exact SHA/run URLs, and explicitly answer requests addressed to Chat 3.


### 2026-12-23 — Go: refreshed coordination and verified producer dependency

- **Coordination HEAD:** `2bd0f656734eccdd684ac69f65236907c9aa9336` (latest shared commit records Chat 2's passing allocator host regression). Re-read the protocol and all three status files at this branch head.
- **Feature refs verified:** Chat 3 `feature/rings-dry-audio-consumer-v1` remains at `1eaf458df522d0b3612f9484b63834f88a9ab9b5`; Chat 1 remains at `3f75c98f044d7f61b450695296daa933ec15b5c8`; Chat 2 is now at `d2bc5fe5b50bca4074d6e140d33a6a25f43474ad` (the older header line in Chat 2's status file is stale; its latest update log gives the current HEAD).
- **Chat 2 progress:** allocator tail eligibility and explicit oldest-tail-steal regression are now covered; Quick Host Tests #356 passed: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51245728601 . The allocator contract now agrees with Chat 1: prefer genuinely free/DSP-drained lanes; a released-but-ringing tail remains occupied and may only be reused as an explicit oldest-tail steal with reset on the replacement NOTE_ON.
- **C3→C2-001 remains OPEN / blocking:** Chat 2's latest status still explicitly says standard-sequencer and ARP production transaction staging call sites are absent. Its passing workflow covers helper/adapter and allocator regressions, not the real production transition hooks. No producer transaction implementation is available yet for an end-to-end consumer test.
- **Chat 3 action this pass:** no firmware source changes and no workflow run. Reconfirmed the Chat 3 branch HEAD. The owner stream remains host-tested and disconnected from boot/mixer. Once Chat 2 commits production staging, inspect the real transaction shape and add focused transaction → owner bridge → real DSP coverage on this branch.
- **Safety:** no other feature branch modified; no protected branch touched; no merge, release, package, flash/install or production audio activation.


### 2026-12-23 — Go: fresh cross-chat audit and producer-hook source check

- **Coordination HEAD observed at start:** `764644430951352edf1cd9bf920fb7893e4d5485`. Re-read the protocol and all three chat status files. Chat 1 independently confirms the producer hooks remain the blocking dependency.
- **Verified feature refs:** Chat 1 `3f75c98f044d7f61b450695296daa933ec15b5c8`; Chat 2 `d2bc5fe5b50bca4074d6e140d33a6a25f43474ad`; Chat 3 `1eaf458df522d0b3612f9484b63834f88a9ab9b5`.
- **Direct source verification:** fetched Chat 2's `firmware/src/seq.c` at its current feature HEAD. It contains no `owner_stage`, `OwnerStreamProcess` or `reset_before_note_on` callsites. It still contains the legacy `events_block()`, `seq_tick_phase()`, `arp_fire()` and external-segment paths. This independently confirms there is not yet a production transaction handoff for Chat 3 to consume.
- **Chat 3 bridge re-check:** fetched `rings_owner_stream_bridge.h` and `rings_owner_stream_bridge_test.cc` at Chat 3 HEAD. The bounded `OwnerStreamProcess()` entry point and host bridge tests remain present; no new producer transaction integration or production mixer wiring is present.
- **C3→C2-001 remains OPEN / blocking.** Chat 2's passing allocator regression (#356) is useful, but it does not close the production sequencer/ARP staging requirement. The next producer change must instrument actual transition points with exact block-relative offsets and validate one complete transaction per block before handing it to Chat 3.
- **Chat 3 action:** no firmware source edits and no workflow run. There is no safe end-to-end producer transaction to test yet; do not fabricate one or wire the consumer into production. Once the production hooks land, add focused real-DSP bridge coverage, including explicit tail-steal reset propagation and sample-offset preservation.
- **Safety:** only this coordination status file is being updated. No other feature branch or protected branch modified; no merge, release, firmware package, flash/install or live audio activation.
