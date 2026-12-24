## 2026-12-24 — User-approved Harbour Rings/Clouds runtime diagnostic package

- User approved creating a diagnostic-only Rings-enabled `.fwsc` for Harbour testing. No hardware installation/flash, release, or merge was authorised.
- **Package build:** workflow #5 / run `51482775910` **PASS** on feature commit `6d6994089af698ee94b4639e2894aa1d4031c2d9`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51482775910 . Artifact: `fm1-harbour-rings-clouds-runtime-diagnostic` (583,007-byte ZIP; expires 7 Jan 2027). It contains `felucca.fwsc` (610,286 B), the manifest, and build log.
- **Package SHA-256:** `1cb12570b68e9e19f8a90734691b3b219d35c056a69d12c3846a7f714bca0c44`.
- **Profile verified in manifest:** `FELUCCA_RIC=1`, `FELUCCA_RIC_RUNTIME=1`, `FELUCCA_CPU2=1`, `FELUCCA_SLICE=0`. The linked image contains `ric_audio_consumer_init`, `ric_audio_consumer_process`, `ric_dsp_init`, and `ric_stereo_reverb_init`; Rings remains CPU1-owned and the CPU2 exclusion guard is retained. This is the opt-in live Rings/Clouds/reverb route, not the old stock FM-1 diagnostic.
- **Build-system correction:** initial package attempt #4 exposed stale exact target object-size expectations in `tools/build.py`. The measured combined target map reports Rings Part 61,804 B, Clouds large buffer 106,432 B, and Clouds small buffer 53,056 B. Updated the expected sizes to those observed target-link values and added a distinct `RIC_RUNTIME_PACKAGE` path: `FELUCCA_RIC=1` without runtime remains a memory-only link; the explicitly enabled `FELUCCA_RIC_RUNTIME=1` profile uses a normal enforcing link and may produce the diagnostic package. The runtime profile still must pass image-slot, RAM and POOL checks before packaging.
- **Follow-up validation:** target link #518 / run `51482750372`, host harness #1206 / run `51482750341`, PI32v2 compile #491 / run `51482750466`, and standalone reverb target diagnostic #17 / run `51482750433` all **PASS** on build-system commit `cda91328`. Combined target memory remains image 551,628 B; RAM free 4,208 B; POOL free 8,256 B.
- **Limit:** stack watermark instrumentation is deliberately disabled in this package. Existing target frame reports are static estimates only; this package does not claim a measured stack high-water or ISR deadline. Harbour exercise/listening remains pending user-side execution. Do not flash/install this package on hardware.
- **Changed files/commits:** `tools/build.py` — `cda913280109af135d9fc05838f7d3d441f783a5`; `.github/workflows/ric-harbour-stack-diagnostic-package.yml` — `2c61d703f20a46a11cc9d89a9de6d99575927ab4` and `6d6994089af698ee94b4639e2894aa1d4031c2d9`. No firmware DSP/audio source was changed for packaging.
- **Safety:** only Chat 3 feature branch build tooling/workflow and its documentation changed. Chat 1/2 feature refs and protected refs remain unchanged.

---

## 2026-12-24 follow-up — target stack-region and frame report

The target linker script reserves the supervisor/interrupt stack region from
`_sstack_lo = 0x01C7A100` to `_sstack_top = 0x01C7C000`, a total of 7,936
bytes. The same target-link report emits per-function frame warnings including:

| Function | Reported frame |
|---|---:|
| `fm1_alnk0_irq` | 160 B |
| `mix_part` | 304 B |
| `ric_audio_consumer_process` | 48 B |
| `OwnerStreamProcess` | 336 B |
| `OwnerStreamBuildPendingCommands` | 348 B |
| `ConsumeNextAction` | 312 B |
| `GroupAllocatorApplyGroup` | 140 B |
| `ric_rings_process_voice_commands` | 1,000 B |
| `rings::Part::ProcessWithVoiceCommands` | 904 B |
| `rings::Part::ProcessInternal` | 784 B |
| `clouds::GranularProcessor::Process` | 84 B |
| `ric_stereo_reverb_process` | 112 B |

These are compiler-reported individual frames, not a proven nested call-chain
maximum. The build's `-Wframe-larger-than` report does not by itself establish
which inlined frames overlap, ABI save areas, interrupt nesting, or actual
runtime high-water. Reverb runs after `mix_block()`, so its 112-byte frame is
not nested under the Rings voice-render call chain. The diagnostic stack
watermark remains the required runtime check; no measured watermark is claimed.
The PI32v2 compiler's isolated `-fstack-usage` capability probe is available,
but a complete translation-unit `.su` call-chain report has not yet been
generated.

---

## 2026-12-24 follow-up — producer-contract integration test and mix-order audit

- The consumer integration smoke test now exercises a real transaction after its empty-block case: one sequencer-owned NOTE_ON and matching NOTE_OFF at the same block-relative sample position. This is the actual T1/T3 producer representation. The consumer intentionally rejects `kVoiceCommandStrum` in `OwnerStreamBuildPendingCommands()`; Chat 2's contract requires T1/T3 to become separate owner-paired NOTE_ON/OFF groups and never exports global STRUM to the owner renderer.
- An initial test-only attempt incorrectly pushed a global `RIC_RINGS_STRUM_T1` action and failed as expected at the consumer boundary. No production defect was indicated. The fixture was corrected to the owner-paired note group and the exact corrected HEAD `292d2677674b6a718784569e912acb0479f1417b` passes host harness #1203 / run `51478345506`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51478345506 . The new test asserts 32 returned frames, active owner/tail state, no consumer fault, and finite OUT/AUX samples. Existing empty-block, Clouds and reverb smoke assertions remain.
- **Mix-order audit:** `core.h` maps live part 0 to project Track 1 / Rings (project track 0) and live part 1 to project Track 2 / Drums (project track 3). `mix_block()` clears the CPU1 accumulator and iterates live parts in that order; Rings' branch stages Clouds before the later Drum contribution is rendered or summed. CPU2's defensive ownership mask still excludes Rings. This confirms the intended Rings-only Clouds input at source level; no runtime timing claim follows.
- Runtime source is unchanged by this follow-up; only `tests/rings_audio_consumer_integration_test.cc` changed in commit `292d2677674b6a718784569e912acb0479f1417b`. No target rebuild was needed for the test-only change. The last source target compile/link remains #490/#517 on `ebf34fdf`, both passing.
- No package, flash/install, Harbour execution, merge or release. Runtime timing, nested stack margin and hardware listening remain open.

---

## Current implementation status — 24 December 2026

The opt-in CPU1 Rings audio path is now wired in source under
`FELUCCA_RIC_EVENT_STAGING && FELUCCA_RIC_RUNTIME`. This section supersedes the
older design-only status notes below; those notes remain as historical audit
records.

- **Boot:** `ric_audio_consumer_init()` runs in main context after optional
  CPU2 startup and before `audio_init()`. It constructs/initialises Rings,
  Clouds and reverb, sets the Rings owner-stream allocator, and prepares the
  default Granular Clouds mode before the ISR can run.
- **Rings dispatch:** The live Track 1 / Rings branch in `mix_part()` consumes
  the validated transaction produced by `events_block()`. It never calls the
  legacy per-voice engine renderer. The owner stream returns complete FM-1-rate
  OUT/AUX blocks; incomplete or failed blocks are not mixed.
- **Clouds:** The Rings stereo contribution is processed through the typed Q15
  workspace before the Drum contribution is summed. Clouds is still advanced
  on successful silent Rings blocks so its own tail can drain. The strict
  Rings-only diagnostic profile omits Clouds.
- **Reverb:** The master output DMA storage is now an array of actual typed
  32-frame Q15 overlay objects. After `mix_block()`, the output is packed
  in-place, processed by the stereo reverb, and expanded before the USB tap.
  The overlay does not add a second output buffer. The click remains after the
  USB tap, as before.
- **Startup defaults:** Model 0 (Modal), polyphony 4, the approved neutral
  Rings performance defaults, 0.5 patch values, and Granular Clouds defaults
  are used. The Rings-specific `P_E0..P_E7` descriptor/preset schema remains
  unresolved: model/polyphony selection and live E2..E5 patch-slot updates are
  not yet connected to the UI or stored track parameters. Do not infer these
  meanings from the legacy reserved engine slots.
- **Failure policy:** A transaction/preflight rejection produces no Rings mix
  for that block and can be retried on the next complete transaction. If a
  processing stage fails after DSP has advanced, `OwnerStreamProcess()`
  latches the stream faulted; subsequent Rings blocks stay silent until a
  coordinated reset/reboot. No unsafe in-ISR retry or partial output is used.
  Clouds is not advanced after that fault, so its tail is not recovered in the
  current implementation.
- **Validation:** Host harness #1192 / run
  `51475703528` passed, including the new real C ABI CPU1 consumer smoke test
  (init, empty 32-frame transaction, Clouds and master reverb calls):
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51475703528 .
  PI32v2 compile-only #481 / run `51475434045` passed and the two-slot target
  link #507 / run `51475434015` passed on functional source HEAD
  `b8b79353`:
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51475434045 ;
  https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51475434015 .
- **Target memory:** Combined Rings+Clouds profile: image 551,628 B, RAM free
  4,208 B, POOL free 8,256 B. Strict Rings-only diagnostic link: image
  471,392 B, RAM free 4,836 B, POOL free 176,440 B. The combined profile is
  only 112 B above the required RAM reserve and 64 B above the POOL reserve.
  Do not add persistent buffers or enlarge DSP histories without another link.
- **DMA object-lifetime follow-up:** Commits `7041f523a2c8f19b441215a3213597090fe5788a` and `ebf34fdf94c2b92128fe3443e997738f02fef9ea` place the entire original DMA buffer and its typed 32-frame overlay views in one enclosing union, with the full-buffer `words[]` member used by DMA and silence operations. This avoids pointer arithmetic across separate per-block union objects while preserving the exact original buffer size. Final target link #517 / run `51476457740` **PASS** on exact feature HEAD `ebf34fdf`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51476457740 . Memory is unchanged: combined profile 4,208 B RAM free and 8,256 B POOL free; strict Rings-only profile 4,836 B RAM free and 176,440 B POOL free.
- **CPU2:** The ownership mask still excludes Rings. The new Rings branch has
  not yet supplied a calibrated cost estimate to the legacy split scheduler;
  Drum offload to CPU2 is therefore not claimed or relied on in this pass.
- **Still unvalidated:** No live hardware/Harbour execution, listening test,
  ISR deadline measurement, or runtime stack high-water result exists. Target
  stack reports show individual frames (for example `mix_part` 304 B,
  `OwnerStreamProcess` 336 B, `OwnerStreamBuildPendingCommands` 348 B,
  `ProcessWithVoiceCommands` 904 B, `ProcessInternal` 784 B); these are not
  a nested call-chain total or runtime watermark.
- **Safety:** No firmware package was created, no device was flashed or
  installed, no merge/release occurred, and protected refs were not changed.
  Those actions remain prohibited by the current approval.

---

## FM-1 track-state mapping audit (23 December 2026)

This audit is deliberately a contract boundary, not a guessed parameter conversion. The existing FM-1 `track_t` exposes the shared parameter array `p[P_COUNT]`, the selected engine and the normal effect state. The Rings slot (engine ID 15) is still `ENG_RESERVED` and has no Rings-specific `param_desc_t` table. Therefore the eight engine parameters `P_E0..P_E7` currently have no authoritative Rings labels, ranges, units, defaults or model/polyphony encoding. Mapping them to Rings fields by index would be speculative and could silently reinterpret saved presets.

| Existing FM-1 state | Safe adapter treatment |
|---|---|
| `t->p[P_LEVEL]`, `t->p[P_PAN]` | Reuse existing native level/pan path in `mix_rings_stereo_effects()`; do not bake these into Rings floats. |
| `t->p[P_DIST]`, `P_ITYPE/P_IA/P_IB/P_IC/P_IMIX` | Continue through the existing mono MID DIST/INSERT callbacks; SIDE remains dry. |
| Track mute bit in `pf.mute` | Reuse the existing shared ramp on MID and SIDE. |
| `t->p[P_E0..P_E7]` | **Unmapped.** Requires an explicit Rings-specific parameter schema and compatibility/default policy before conversion to model, polyphony, `ric_rings_performance_t` and `ric_rings_patch_t`. |
| `P_ROOT/P_SCALE/P_QUANT/P_TRANS/P_CHRD/P_VOIC` | Do not infer tonic, quantization, chord or voicing semantics from names alone. Specify and test their relationship to the Rings performance fields first. |
| `t->engine` / `t->eng_req` | ID 15 remains hidden from generic `ENGINE_ORDER`. A dedicated RIC part-level branch must select Rings without invoking legacy per-voice allocation/render. |
| `ric_rings_event_transaction_storage.transaction` | Consume exactly once after `events_block(n)`; transition to workspace only after every transaction action is expanded and delayed commands are retained. |

The next implementation prerequisite is a versioned, Rings-owned `P_E0..P_E7` schema (five model IDs, supported polyphony values 1/2/4, model-specific patch fields, performance fields, and reset/default behaviour). It must preserve old project/preset loading semantics and be validated for all five models. Until that schema exists, implement only a pure adapter over an explicit typed configuration supplied by the Rings parameter layer; do not read undefined `P_E*` meanings or make engine ID 15 selectable. This keeps the current two-slot RAM/POOL margins untouched and allows Track 2's DRUM path to remain unchanged.

# Rings audio consumer integration contract

Status: design/audit only. This document does not connect the DSP to the FM-1 audio path.

## Current verified boundary (updated 23 December 2026)

- `events_block(n)` runs before part rendering in `mix_block()`. The shared `ric_rings_event_transaction_storage` is initialised at block start, populated by producer adapters, and validated before the consumer can read it. Invalid or overflowed blocks fail closed to release-only actions.
- Chat 2's producer branch `feature/marbles-midi-event-producer-v1` is at `2ad07f52343c0e47eecaf89ad174e77198b3772b`; Quick Host Tests #390 passed on that exact HEAD: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51272043416 . Production call sites stage keyboard and MIDI note/release groups, standard-sequencer owner transitions, ARP owner ON/OFF groups, and scheduled Marbles triggers.
- Marbles T1 and T3 are converted by `marbles_rings_trigger_plan_append()` into separate owner-allocated, same-sample NOTE_ON/NOTE_OFF pairs in the sequencer lane, preserving the event sample offset and distinct owner IDs. T2 remains master-clock-only. These are not raw global STRUM actions.
- `OwnerStreamProcess()` consumes one complete validated transaction per FM-1 input block. It creates a fresh cursor, expands note-group/release actions into the public 16-byte owner-command ABI, maps each source offset to an absolute Rings-rate frame once, retains FIR-delayed commands across blocks, and dispatches bounded 24-frame chunks. Raw global STRUM actions fail preflight.
- The owner-command C ABI is `ric_rings_process_voice_commands()`, with per-lane tail-energy/drained queries. Sample-positioned reset markers apply at the exact NOTE_ON sample; String LFO phase and lane-local random state continue through a steal.
- The host-tested stereo-effects helper `mix_rings_stereo_effects()` in `fx.c` uses the compact two-buffer adapter: convert OUT/AUX, split widened MID/SIDE, run the existing mono DIST/INSERT state on MID only, apply the existing shared `perf_mute_sd()` ramp to MID and SIDE, reconstruct stereo, then apply native level/pan. It does not apply legacy spread a second time or call reverb. Pinned host harness #51293931965 passed the dedicated `rings_stereo_mid_side_test.c` step, including round-trip identity, side preservation, callback order, shared ramp, insert-tail continuation, overlap/overflow rejection and compact-path atomicity. The helper remains deliberately unused by `mix_part()` pending separate production activation approval.
- The producer handoff, owner consumer, and stereo-effects helper are host-tested, including pinned Rings C ABI coverage, but neither `OwnerStreamProcess()` nor `mix_rings_stereo_effects()` is called by `mix_part()`, boot, or the live audio path. The CPU1-only Rings policy remains: do not move Rings rendering to CPU2.
- Reverb remains an independent C ABI node; `mix_block()` does not call it, and the current Rings adapter does not consume optional Clouds output. Keep the required order Rings → optional Clouds → reverb → stereo output; exact routing remains unimplemented.
- The PI32v2 target compile-only probe #51293858739 passed **11/11** on Chat 3 HEAD `4881503`; `OwnerStream` is **5,168 B** and the producer transaction is **4,336 B**. Chat 2's typed `ric_rings_event_storage_t` union is now used by the integration branch: its transaction view is live during `events_block()`; after complete transaction expansion, `OwnerStreamBeginWorkspace()` reuses the same backing as the bounded command/exciter/OUT/AUX workspace. The workspace is 2,716 B, so the union remains 4,336 B. The 10-byte packed pending-command record and 24-tap mono converter are also included. The combined two-slot target link #51293858754 passed: image **509,228 B**, RAM **69,452/73,728 B** (**4,276 B free**), POOL **360,384/368,640 B** (**8,256 B free**). This clears the 4 KiB RAM and 8 KiB POOL reserves by only **180 B** and **64 B**, respectively. The strict Rings-only candidate also passed: image **429,488 B**, RAM **68,816/73,728 B** (**4,912 B free**), POOL **192,200/368,640 B** (**176,440 B free**). These are diagnostic links only; the owner consumer is still not initialized or called from the live audio path.
- The Rings/Clouds ABI is constructed and initialised only through explicit entry points; the normal boot path retains a link anchor and does not start DSP.

### Implemented independent converter reduction

- Chat 3 commits `b5e768c`, `8829241`, and `6a5b204` add a dedicated 24-tap mono up-converter for the FM-1 → Rings path and switch `OwnerStream.to_rings` to it. The generic bidirectional mono converter remains unchanged; the stereo downsampler still retains its full 96-tap histories.
- Pinned Rings host harness #51283116578 passed **90/90** on exact HEAD `6a5b204`: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51283116578 . The rate-adapter test compares 12,000 input samples against the generic up-converter and verifies exact phase/write state and sample equality within 1e-7.
- PI32v2 target compile-only #51283110243 passed **11/11** on `8829241`; the mono converter field is now **104 B** (was 396 B), and OwnerStream is **5,168 B** (was 5,460 B): https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51283110243 .
- The combined two-slot link substep #51283110020 now reports **724 B free RAM** (73,004/73,728 B used) and **8,896 B free POOL**. The mono-history change recovered 288 B exactly; RAM remains 3,372 B short of the required 4 KiB reserve. The strict Rings-only substep passed the Clouds-symbol exclusion check but failed the RAM reserve at 1,356 B free (below 4 KiB). No package was produced.

## Historical target-memory redesign proposal — superseded by typed storage union

The following proposal is retained as an audit record. The typed transaction/workspace union, 10-byte pending records, and 24-tap mono converter have since been implemented and target-linked; the old estimates below are historical and must not be used as current memory figures:

1. **Shared transaction/workspace lifetime:** The transaction is only live from the start of `events_block()` until `OwnerStreamProcess()` has completed its read-only preflight and command expansion. After all producer records have been expanded into the persistent pending queue, the transaction bytes are dead for that block. The same backing region could then become the consumer's transient exciter/output workspace. This requires a typed shared storage wrapper/accessor agreed with Chat 2; do not create mismatched C/C++ declarations or rely on linker aliasing.
2. **Pending bound:** A validated transaction expands to at most 64 owner commands. A previous block's delayed commands and the new block's commands can coexist during preflight, so a 64-entry persistent queue is only safe if the consumer is changed to merge/dispatch the two streams without requiring 128 stored entries, and a worst-case proof shows no more than 64 commands remain delayed after a block. Test 64 commands mapped beyond one block, followed by 64 new commands, including same-sample chord batches and reset-marker chunk checks. Until that proof exists, keep the current 128-entry queue.
3. **Compact persistent pending record:** The renderer needs only the mapped one-byte block offset, owner ID, kind, source, voice, note, velocity, batch index/count/kind and reset marker. A packed internal record may therefore be 12 bytes rather than the public 16-byte ABI command, but conversion back to the public ABI must be exact and covered by round-trip tests. This is a candidate, not yet adopted.
4. **Mono converter history:** `to_rings` is initialized only in the FM-1 → Rings direction, whose FIR uses 24 taps, while its current history reserves 96 floats. A 24-float history is mathematically sufficient for this direction and would save 288 B, subject to phase/partition/impulse regression coverage. Do not alter the stereo 96-tap downsampler history.
5. **Target budget estimate:** Reusing the transaction backing for the existing 2,152 B transient workspace saves 2,152 B; reducing the persistent queue from 128 to 64 compact 12-byte records saves 1,280 B; reducing the mono history from 96 to 24 floats saves 288 B. The combined estimate is 3,720 B, versus the 3,660 B currently needed to reach the 4 KiB RAM reserve. This leaves only about 60 B of theoretical margin before linker/alignment/other integration costs, so it is not an acceptable final result without further measured savings and a real combined target link. It is only a direction for investigation.
6. **Failure atomicity and lifetime tests:** Producer transaction bytes must not be overwritten before the consumer's complete expansion pass. The previous pending queue and allocator must remain intact on any preflight failure. After successful expansion, no transaction pointer/cursor may survive; delayed commands must be copied into persistent pending records before the workspace is reused. Verify the exact event order, owner IDs, reset markers, mapped offsets, tail bookkeeping and output against the existing host reference before target linking.

No source layout, producer capacity, storage declaration, pending bound or converter history has been changed by this proposal. Chat 2's agreement is required for the typed shared storage wrapper; Chat 3 owns the consumer-side implementation and target proof once the contract is agreed.

## Producer coordination gate — producer staging resolved; audio activation still gated

The producer-side source call sites and transaction staging are present on Chat 2's branch `feature/marbles-midi-event-producer-v1` at `e4bafe25c18c282165ffdc28e60b5e596205ee58`. Chat 2's bounded preflight removes the 4,336-byte automatic transaction copy from the scheduled Marbles path, and its typed storage declaration replaces the standalone transaction symbol. Chat 3 has ported only the small storage declaration adaptation into its own integration branch; Chat 2's feature branch was not modified. The shared storage union is now consumed in the intended lifetime order: producer transaction first, complete owner-command expansion into persistent pending records second, transient workspace reuse third. Host harness #51293931965 passed **90/90** on exact Chat 3 HEAD `4881503`; target compile-only #51293858739 passed **11/11**; target link #51293858754 passed both combined and strict Rings-only candidates with the margins above. No audio-block stack high-water measurement has yet been recorded.

The target memory reserves now pass, but only narrowly in the combined two-slot diagnostic (180 B RAM and 64 B POOL beyond the stated reserves). Treat that as a hard integration constraint: do not add persistent or static buffers, increase event capacities, or enlarge DSP histories without a fresh target link. The owner consumer remains host-tested and is not wired into production audio.

Production mixer/boot activation remains disabled: the host-tested consumer and stereo adapter are not wired into `mix_part()`; optional Clouds output and downstream reverb are not connected in the required order; combined target memory has only 180 B RAM and 64 B POOL beyond the required reserves; and CPU1/boot ordering, target timing, listening, and hardware validation remain outstanding. No live-audio activation is implied by producer readiness.

## Required consumer shape

The host-tested `OwnerStreamProcess()` implements the rate-converting transaction-to-owner-command bridge, and the host-tested stereo helper implements the native OUT/AUX mid/side effects and ramped-mute policy. The remaining work is production integration and its separate CPU1/boot, optional Clouds/reverb, timing, stack-watermark, and hardware-validation gates; do not treat either host-tested helper as live audio routing.

1. Validate and retain the complete transaction before advancing any converter or DSP state.
2. Iterate actions with `ric_rings_event_transaction_next()`; do not copy the potentially large action stream into another stack array.
3. Preserve sample offsets, source identity, owner ID, note-group kind, velocity, and the saved pitch set. Handle NOTE_ON, NOTE_OFF, RETRIGGER, MIDI release masks, block-start RELEASE_ALL, and timed RELEASE_ALL.
4. Expand a chord group as one same-sample transition. Do not call legacy `Part::Process()` once per chord tone or use one-sample segmented calls; those approaches advance DSP time or restart block interpolators.

### Pinned upstream Part limitation

The pinned upstream `rings::Part` API is not a note-group voice allocator. Its `Process()` receives one `PerformanceState.note` and one `strum` flag for the whole call. On a strum it updates only `note_[active_voice_]`, advances `active_voice_`, and the internal Plucker trigger is likewise restricted to that active voice. The remaining voices continue rendering their resonators, but do not receive independent owner-aware note-on/off transitions. `set_polyphony()` changes the number of continuously rendered voices; it does not provide per-voice event ownership.

Consequently, setting polyphony to four and calling `Process()` once per chord pitch is not a valid chord implementation: each call advances the full DSP block and changes the active voice. The implementation needs a Rings-side event-aware DSP entry point that accepts the validated action cursor and applies all pitches in a group atomically at the group's sample offset. It must maintain a per-voice owner/pitch assignment and independent excitation/release state while running each DSP voice continuously for the full block. A group that cannot be allocated without stealing an audible tail must fail closed or follow an explicitly tested allocation policy; it must not silently retune a ringing voice.

### Required upstream DSP refactor seams

The pinned `Part::Process()` loop currently copies the external input only into `resonator_input_` for `active_voice_`; all other voices receive a zero-filled buffer. `RenderModalVoice()` and `RenderFMVoice()` gate their internal excitation on `voice == active_voice_ && performance_state.strum`, while `RenderStringVoice()` gates its Plucker trigger the same way. A group-aware implementation therefore cannot be achieved by changing only `note_[]` or `active_voice_`.

The minimum coherent refactor is:

1. Replace the single `active_voice_` excitation decision with a bounded per-voice event schedule for the current block. Each voice needs its own assigned pitch, owner/source identity, event cursor, and trigger/release state.
2. For each sample offset, apply all members of one note group to the selected voice slots before rendering resumes. Equal-offset group members are one atomic allocation decision; they must not be serialized into successive sample offsets.
3. Make excitation voice-local. Each voice must receive its own correctly filtered input/exciter buffer, and Modal, FMVoice, and Plucker trigger paths must consume that voice's own trigger offsets. Sympathetic-string cross-coupling must remain continuous and be tested separately.
4. Preserve continuous resonator/filter/envelope/LFO state across the block. A voice with a released owner remains allocated while its measured output tail is above the reuse threshold; release changes ownership/gate state, not the DSP object's lifetime.
5. Keep OUT/AUX accumulation and the limiter at the existing full-block boundary. The implementation must not call the current full-block `Process()` once per event or chord member.

This is a Rings DSP refactor, not a safe extension of the current two-event T1/T3 API. The existing strum API and its regression tests should remain intact as a separate compatibility path until the new group API passes equivalence and tail tests.

### Measured per-voice output boundary

The project-owned per-voice scratch overlay now exposes a read-only Part::voice_peak(voice) observer. After each voice renderer completes, it measures the maximum absolute sample across that voice's native OUT and AUX buffers, before either buffer is accumulated into the shared OUT/AUX outputs. The observer is reset for every voice at the start of each block, including bypassed blocks, and out-of-range queries return zero.

Taking the maximum of both native output legs is deliberately conservative for polyphonic mode, where the final mix uses their difference and routes odd/even voices to separate channels. Cancellation in the later stereo sum therefore cannot make an individually ringing voice appear quiet. This meter is pre-limiter and pre-Clouds/reverb; downstream effect tails are not part of a Rings voice's allocation lifetime.

GroupAllocatorObserveTailFloat() adapts the native floating-point peak to the consecutive-quiet-block policy. A sample at the threshold counts as quiet. NaN, infinity, negative peaks, or invalid thresholds are treated as loud observations and reset the quiet window, so invalid meter data cannot prematurely free a resonator.

This is measurement infrastructure only. The current transaction consumer still does not own the live Rings DSP voice schedule, and no production path yet calls the observer or releases allocator slots from its readings. Do not enable live audio on the strength of this observer alone; the owner-aware per-voice renderer and full chord/release/tail tests remain required.

### Exact pinned-source refactor hotspots

Inspection of the pinned `rings/dsp/part.cc` identifies the concrete sites that must change together:

- `Part::Process()` lines 480-494 runs one `NoteFilter`, updates only `note_[active_voice_]`, and rotates one `active_voice_` on each strum. Replace this global transition with an ordered block event walk that applies owner-aware groups at their exact sample offsets.
- `Part::Process()` lines 512-518 copies external input into the shared `resonator_input_` only for `active_voice_` and fills it with silence for every other voice. A polyphonic event-aware renderer needs distinct per-voice excitation buffers or an equivalent bounded per-voice segment pipeline; a single shared buffer cannot represent simultaneous independent voice excitation.
- `RenderModalVoice()` and `RenderFMVoice()` trigger their internal exciter only when the loop voice equals `active_voice_`. Their trigger path must instead consume voice-local event state while each voice's DSP object continues processing once over the block.
- `RenderStringVoice()` has the same active-voice restriction for Plucker triggering and currently uses shared `resonator_input_` and `noise_burst_buffer_`. Plucker/noise buffers and trigger scheduling must be voice-local.
- `RenderStringVoice()` also derives sympathetic-string coupling from the current voice's string-0 output into shared `sympathetic_resonator_input_`. The refactor must preserve the intended within-voice string coupling and avoid cross-contaminating independent note owners.
- The final `Part::Process()` accumulation (polyphony-one OUT/AUX split versus odd/even voice dispatch) and its full-block limiter/reverb stages must remain single-pass after all voices render.

Implementation guardrail: do not patch only `active_voice_` selection or only the `note_[]` assignments. The shared excitation buffers and active-voice-gated trigger paths are coupled to the current monophonic-excitation design; partial edits would either silence chord members or feed one member's excitation into another voice.

### Additional state that must become voice-local

- `NoteFilter note_filter_` is currently one Part-wide smoother. `Part::Process()` advances it once from the single `PerformanceState.note` and `strum`, then writes its stable/current note into the active slot. A group renderer cannot reuse that one filter serially for several chord pitches. Decide explicitly whether each voice gets its own pitch transition/filter state or whether group pitches are already final and bypass this legacy smoothing path; test glide and retrigger continuity either way.
- `active_voice_` also selects the excitation-filter cutoff (`Part::Process()` around lines 501-513). The per-voice event state must decide which voices are actively excited at each event segment, without accidentally lowering all held voices to the inactive cutoff.
- `RenderStringVoice()` uses `lfo_[i]` and `string_[i]` indexed by the flattened string slot `voice + string * polyphony_`. Changing polyphony/model still invokes `ConfigureResonators()` and resets resonator/string state. The event refactor must not use polyphony changes as a voice allocator or as a way to resize chord groups during playback.
- `RenderModalVoice()` injects its internal pulse at sample zero of the supplied render span; `RenderFMVoice()` triggers an internal envelope before processing the span; Plucker triggers before processing its noise buffer. For nonzero event offsets, these trigger mechanisms need offset-aware entry points or segment-aware per-voice trigger cursors while preserving continuous state. Segmenting each voice's DSP at event boundaries is distinct from calling the whole `Part::Process()` repeatedly: each voice must still advance exactly once per sample and block-level post-processing must remain once per block.

These are not optional polish items: pitch smoothing, excitation-filter mode/cutoff, and internal-exciter trigger timing are all currently coupled to the one active voice and must be covered by host regressions before the new entry point is considered complete.

### Sympathetic-string coupling must be scoped per note voice

`RenderStringVoice()` uses the Part-wide `sympathetic_resonator_input_` scratch buffer. For each note voice it renders string 0, overwrites that buffer from `out_buffer_ - aux_buffer_`, then uses the buffer as the input to strings 1..N for that same voice. This is an intentional within-note sympathetic coupling path, not a global bus.

Consequently, the event-aware polyphonic renderer must provide a distinct coupling scratch buffer for each note voice (or an equivalent strictly voice-scoped dataflow). Reusing the existing Part-wide buffer while interleaving voices would allow the most recently rendered voice's string-0 output to excite another voice's sympathetic strings. Keep the existing per-note string slot mapping `voice + string * polyphony_` and verify isolation with deterministic two-voice tests, while also proving that each voice retains its own internal sympathetic response.

### Full-block and event-segment processing boundary

The upstream loop renders voices serially and accumulates each voice into OUT/AUX immediately. A sample-offset implementation may use bounded segments internally, but must define a deterministic ordering for simultaneous group allocation and per-voice segment advancement. For every segment, each active/tailing voice must advance exactly the segment length once; event state is applied before the segment beginning at its offset. The complete block must still perform output accumulation, optional reverb and limiter exactly once at the original block boundary. Tests must include events at offset zero, adjacent offsets, the final legal sample, and multiple simultaneous chord members.
5. Map source-block sample offsets through the same input-to-Rings sample-rate conversion used by the continuous streaming path. Equal-offset ordering and coincident T1/T3 identity must remain deterministic.
6. Keep resonators, strings, Pluckers, FM envelopes, filters, delay state, LFOs, and output limiting continuous across event boundaries and across blocks.
7. A logical NOTE_OFF releases ownership; it must not cut the resonator tail. A DSP voice slot cannot be reused while its measured tail is still audible.
8. Render Rings on CPU1 only. Preserve the existing Rings exclusion from CPU2 dispatch.
9. Feed independent Rings OUT and AUX into the existing stereo render hand-off, then preserve the host part level, pan, mute, insert, and master stages.

## Boot and audio ordering

The DSP lifecycle must be explicit. If enabled, construct and initialise the Rings instance after CPU2 startup and before `audio_init()`. Do not initialise DSP from the audio interrupt. Keep the current link-anchor-only boot path until the complete consumer is ready and tested.

## Acceptance gates

- Complete source coverage: keyboard, MIDI, sequencer, ARP, strum, bulk release, panic, and overflow/fail-closed.
- Full transaction validation occurs before any DSP/converter mutation.
- Same-sample chord groups excite all intended notes at one sample, not an arpeggiated sequence.
- NOTE_OFF and RELEASE_ALL release ownership without abruptly cutting tails.
- Voice reuse waits for a tested per-voice quiet-tail condition; no hard timeout.
- Sample-rate conversion preserves event ordering and offsets at block boundaries.
- All five retained Rings models are tested; unsupported event combinations fail closed without mutating DSP or outputs.
- Continuous multi-block state, independent OUT/AUX routing, and no-event/offset-zero equivalence pass the pinned host harness.
- CPU1/CPU2 ownership and boot ordering pass target compile/link diagnostics.
- No firmware build is treated as a hardware-performance result; no flashing, installation, merge, or release is part of this stage.

## Explicit non-goals

- No changes to `seq.c`, `midi_control.c`, or MIDI ownership/CC123 behaviour from this audio workstream.
- No CPU2 Rings rendering.
- No production audio routing until the separately gated mixer/boot activation, target memory/CPU timing, Clouds/reverb order, and explicit user approval are complete. Producer staging and the host-tested note-group consumer are available but are not live-wired.

## Historical audit snapshots (superseded by the current verified boundary above)

The dated producer/consumer audits below preserve what was true at their
recorded revisions. Their conclusions that sequencer/ARP/Marbles staging,
sample-exact owner resets, or the owner-command streaming bridge were missing
are historical and must not be used as current integration gates. The latest
producer and consumer state is summarised at the top of this document.

## Historical producer-branch source audit (2026-12-18; superseded)

The producer branch `feature/marbles-complete-generator` was rechecked at `0b8626bcda137411e022be1dc154425bad6cbe68`. The producer handoff is now partially implemented:

- Physical keyboard NOTE_ON/OFF groups are staged in `key_on()` / `key_off()` for the Rings track when direct-key mode is active (ARP mode is off). The group preserves the physical key owner and complete chord pitch set.
- MIDI NOTE_ON/OFF groups are staged in `midi_play()` / `midi_release()`, retaining channel/source-note identity and the captured sample offset. MIDI panic / track-silence paths also stage release-all events.
- No production sequencer group staging is present at `seq_step()`: its note-on and note-off transitions still use the legacy `trk_note_on()` / `trk_note_off_owned()` path. The sequencer lane therefore remains unpopulated by the current production adapter.
- No production ARP group staging is present at `arp_fire()`, `arp_chord()`, `arp_off()`, or `arp_silence()`. Both single-note and CHORD-mode ARP transitions still use legacy note dispatch.
- Marbles transport/generator work is present, but it is not a Rings trigger bridge. The generated note, gate, pulse, step, and sample offset are stored in `marbles_event_*` fields; this audit found no production call that pushes those events into the transaction's sequencer/ARP/strum lanes or the standalone Rings trigger scheduler.
- The transaction is validated at the end of `events_block()`, but validation cannot compensate for producer lanes that were never populated.

This confirms the consumer gate remains closed. The audio workstream must not patch these producer-owned call sites; the MIDI/ownership workstream should finish the sequencer, ARP, and Marbles adapters and their tests first. In particular, the existing transport timeline records MIDI clock/start/continue/stop timing; it must not be mistaken for Marbles-to-Rings note or T1/T3 trigger delivery.

## Pinned DSP scratch-memory estimate (2026-12-18)

The pinned `rings/dsp/dsp.h` sets `kMaxBlockSize = 24`; `part.h` currently allocates one 24-float array each for `resonator_input_`, `sympathetic_resonator_input_`, and `noise_burst_buffer_`. On the FM-1's 32-bit float ABI, these three shared scratch arrays occupy 288 bytes total.

A straightforward fully voice-local replacement for the three arrays at `kMaxPolyphony = 4` would allocate three arrays per voice: `3 × 4 × 24 × 4 = 1,152` bytes, an increase of **864 bytes** over the existing scratch storage. This excludes the additional owner/pitch/event-cursor state and any alignment/padding. It is a bounded and relatively small RAM cost, but it must be measured in the target link map rather than assumed free.

The existing `out_buffer_` and `aux_buffer_` can remain shared because voices are rendered serially and accumulated before the next voice; only the excitation, Plucker-noise, and within-voice sympathetic-coupling dataflows need isolation. This is the preferred first implementation shape to evaluate before attempting a more complex segment-buffer scheme. Do not use stack allocation for four full sets of these buffers; keep persistent scratch in the `Part` object so audio-stack usage remains bounded.

Producer branch was also observed advancing during this audit: `a93f60f975eba3156b5b0aac20aa71203bec3ff5`. The source-call-site check at that head still found only keyboard and MIDI transaction staging; no production sequencer, ARP, or Marbles-to-Rings adapter calls were present in the inspected producer files.

## Follow-up producer adapter audit (2026-12-18)

The producer branch now contains standalone adapter headers and host tests that were absent from the previous audit:

- `rings_seq_owner_transaction.h` converts a validated owner transition plan into sequencer-lane note groups (up to eight operations per plan).
- `rings_arp_owner_transaction.h` stages complete ARP chord groups with owner identity and saved-pitch semantics.
- `marbles_rings_adapter.h` maps X1/X2/X3/Y modulation into a projection of Rings PerformanceState/Patch fields; its comment explicitly says this projection is not ABI-compatible with the upstream DSP structs.
- `marbles_rings_trigger_bridge.h` builds a bounded, sample-offset-preserving T1/T3 trigger plan and can append it to the Rings transaction.
- Dedicated host tests exist for the sequencer, ARP, Marbles parameter adapter, and Marbles trigger planner.

However, source-call-site inspection at producer HEAD `a93f60f975eba3156b5b0aac20aa71203bec3ff5` found no references to these adapter APIs in `seq.c`, `midi_control.c`, or `fx.c`. The headers and tests are preparatory components, not production event staging. The live transaction validation at the end of `events_block()` therefore still does not receive sequencer/ARP/Marbles events through these adapters.

Two integration cautions are recorded for the producer owner:
1. Historical audit (superseded 23 December 2026): `marbles_rings_trigger_plan_append()` copied the entire `ric_rings_event_transaction_t` to a local stack variable before appending. Chat 2 commits `127b787` and `2ad07f5` removed this copy using bounded preflight and staged note groups; see the current producer gate above. The transaction is explicitly bounded to at most 4,400 bytes by its host test. If this helper is called from the audio ISR, that copy creates a roughly 4.4 KiB stack frame before ordinary call overhead. Prefer a bounded preflight/reservation approach or a persistent scratch transaction whose stack and concurrency costs are explicitly budgeted.
2. The Marbles trigger planner correctly marks nonzero offsets, multiple events, and simultaneous T1/T3 identity as requiring a future offset-aware Part API. It must not be reduced to the legacy single block-level strum boolean except for its explicitly flagged single event at offset zero.

The ARP and sequencer adapter tests validate their standalone conversion helpers, but they do not prove that the live producer state machines call them, preserve owner/pitch snapshots across gates, or route the resulting transaction to a consumer. No producer-owned files were modified by this audio workstream.

## Scheduler boundary: not yet a note-group consumer

The isolated `rings_voice_event_scheduler.h` is currently a tested ownership-timeline primitive, not the transaction consumer described above. Its `Event` contains one stable/current note pair and one T1/T3 source mask; it has no owner ID, source lane, NOTE_ON/OFF/RETRIGGER kind, velocity, or saved multi-pitch group. Its two-event-per-block limit is also far below the transaction's bounded multi-lane capacity.

Do not expand one `ric_rings_note_group_t` into several scheduler `Event` values and feed them through `ProcessBlock()`. That would rotate ownership once per chord member and serialize a same-sample chord into successive voice transitions. It would also discard the transaction's owner identity and note-off semantics. The existing scheduler remains useful for validating sample-offset ownership spans and normalising per-voice frequency changes in its current isolated tests, but it must not be presented as production group allocation.

The next consumer-side implementation must introduce a separate group-aware allocation plan with these properties:
- one input action retains its original sample offset, source, owner ID, operation kind, velocity, and complete pitch set;
- all pitches in one group are allocated as one atomic same-sample decision before any voice renders the segment beginning at that offset;
- NOTE_OFF and RELEASE_ALL update owner/gate state while DSP tails continue; RETRIGGER is scoped to the matching owner/pitch set;
- allocation failure is explicit and fail-closed, with no silent retuning of a voice that still has an audible tail;
- the plan is bounded from the transaction's declared capacities and uses caller-owned/static scratch, not a full transaction copy on the audio stack;
- the existing isolated scheduler tests remain compatibility tests and are not treated as evidence that the group allocator or DSP consumer is complete.

This boundary is intentionally documented before implementation so a later adapter cannot accidentally make a chord sound arpeggiated or erase note ownership while reusing the simpler scheduler.


## Allocator / sequencer adapter compatibility gate

The bounded note-group allocator accepts one complete owner/pitch group per
NOTE_ON, NOTE_OFF, or RETRIGGER. The current sequencer owner-plan adapter
(`ric_rings_seq_owner_stage_plan`) expands a plan into one-note groups, even
when several consecutive operations share one owner ID. These shapes are not
compatible with the allocator's atomic-owner contract: the second one-note
NOTE_ON for the same owner is rejected as a duplicate owner, and a one-note
NOTE_OFF cannot release an owner that currently owns a multi-note chord.

Do not connect this adapter directly to the allocator. Before integration,
the producer-side staging boundary must coalesce each contiguous operation
run with the same kind and owner into a single note-group event, preserving
the plan's operation ordering (for example, slide ON-new-pitches then
OFF-old-only-pitches; ordinary note OFF-old-chord then ON-new-chord). The
consumer must still apply each group atomically at its original sample offset.
A producer adapter change and its transition tests belong in the producer
workstream; this consumer branch documents the gate and does not alter the
producer-owned transition or adapter files.


## Preflighted streaming note-group timeline (21 December 2026)

Added `firmware/src/rings_note_group_timeline.h` and
`tests/rings_note_group_timeline_test.cc` on the isolated dry-consumer branch.

The new timeline performs a complete allocation preflight against a private
copy of the current four-voice ownership/tail state before any DSP or sample
rate converter can advance. It then exposes a streaming cursor that returns
one transaction action at a time with at most four commands of caller-owned
scratch. A chord remains one atomic same-offset action; release and bulk
release preserve DSP tail occupancy. Tail-drained acknowledgements remain
available after the event cursor reaches block end.

The pinned Rings host workflow now includes this test and the isolated branch
in its trigger filters. No workflow run is visible for these commits yet, so
the new test is not reported as passing.

This is the preflight/command boundary only. It does not render audio, modify
the pinned Rings DSP, attach the C ABI to `mix_part()`, or enable engine ID
15. The next implementation step is the separate upstream `Part` refactor:
voice-local excitation/sympathetic/noise scratch, per-voice owner and trigger
state, and one full-block render with event-bounded per-voice spans. Clouds
remains bypassed for that first dry renderer.

## Voice-local Rings working buffers (21 December 2026)

The pinned upstream `rings::Part` already owns separate stateful DSP objects for each voice: Modal resonators, FM voices, excitation filters, Pluckers, string banks and LFOs. Its five block-sized working buffers were shared across the voice loop: resonator input, sympathetic feedback input, noise burst, output and auxiliary output. Sharing the sympathetic feedback and transient scratch across sequential voice renders risks one voice consuming another voice's intermediate data.

The project-owned `tools/apply_rings_per_voice_scratch.py` overlay changes those five working buffers to `[kMaxPolyphony][kMaxBlockSize]` and indexes each with the current voice. It does not split a DSP block into repeated partial `Part::Process` calls: each voice's filter, resonator/string/FM/plucker state continues through the complete block. The new host test exercises finite, non-silent two-voice renders for all five product models.

This is an isolated DSP preparation step only. It does not connect the C ABI to `audio.c`, does not replace `mix_block()`, does not enable a product engine slot, and does not yet produce Rings audio in the firmware. The added per-voice scratch storage must be measured in the FM-1 target build before it can be accepted; no memory budget or baseline is changed here.

## Producer and mixer boundary audit (21 December 2026)

The next integration gate was traced against the current branch source. The event
transaction has separate keyboard, MIDI, sequencer, ARP, strum, and release-all
lanes, but the current producer wiring is incomplete:

- The physical-key path stages a complete keyboard chord group in
  `key_on()` / `key_off()`. Its transaction owner is the physical key, and
  the saved chord is reused for release.
- Panic/release-all is staged for a Rings project track.
- The legacy `input_on_at()` / `input_off_at()` path still writes the older
  `ric_rings_note_event_batch`; it does not populate the new transaction.
- The sequencer's `seq_tick()` note-on, tie, slide, ratchet and release
  transitions still call the legacy `trk_note_on()` /
  `trk_note_off_owned()` path. The ARP's `arp_fire()` / `arp_off()` path
  does the same. Neither currently stages its transaction lane.
- MIDI note input is routed through `midi_event()` and the legacy note-owner
  path; the new MIDI group and bulk-release transaction lanes are not yet
  populated by that path.
- Marbles currently publishes a control-rate event snapshot
  (`marbles_event_offset/note/gate/pulse/step`); that snapshot is not yet
  translated into a Rings note-group transaction or the Rings strum lane.
- `fx.c:mix_block()` calls `events_block(n)` and then mixes the legacy
  track renderer. It has no Rings consumer call. The ABI implementation
  retains a global `rings::Part`, but no audio-mixer call invokes its
  event-aware processing entry point.

Therefore a valid transaction today is not yet a complete representation
of what the existing sequencer, ARP, MIDI and Marbles can play. Connecting the
consumer now would silently omit those sources and is not safe. The required
order is to stage each producer's complete owner transition (including saved
chord identity, ties/slides, ratchets, overlapping MIDI owners, and releases),
validate/preflight the combined transaction, then invoke the Rings renderer
from the Rings track's mixer slot. Preserve the existing drum track, stereo
mix/master and reverb path; Clouds remains bypassed for the first dry-output
milestone.

This audit changes documentation only. It does not modify the firmware,
enable a Rings engine ID, change target budgets, or claim audible FM-1 output.

## Sequencer staging timing boundary (21 December 2026)

A direct call-site trace of `seq_tick()`, `seq_play()`, `seq_nd_due()`,
`seq_step()`, and `seq_ratchet()` confirms that the sequencer owner planner
cannot yet be connected by simply calling its staging adapter from
`seq_step()`.

The planner correctly describes the logical owner transitions (NOTE replaces
the prior chord, SLIDE retains the owner while changing its pitch set, TIE
retains the gate, RELEASE relinquishes the chord, and RATCHET retriggers the
same owner). However, `seq_step()` currently receives only the musical step
period and index; it does not receive the absolute sample offset within the
current audio block.

That missing offset is not always zero:

- Normal sequencer steps can be delayed by `nd_late` or played early through
  `nd_early` in `seq_nd_due()`.
- Ratchet repeats are fired from the evolving `seq_pos` in
  `seq_ratchet()`, not necessarily at the step boundary.
- External-clock processing calls `seq_tick()` in bounded clock segments;
  each segment has a distinct offset within the enclosing audio block.
- The same `seq_step()` function is also used by stopped-transport step
  audition, which must not accidentally stage live Rings transaction events.

Therefore, staging at offset zero, or deriving the offset from the step index
alone, would mis-time nudges and ratchets and could reorder coincident events.
The safe producer change must explicitly propagate an enclosing-block sample
base through the normal and external-clock `seq_tick()` paths, then combine
that base with the exact local due position when `seq_nd_due()` and
`seq_ratchet()` invoke a step. Step audition must remain outside the live
transaction. The producer adapter must also coalesce contiguous same-owner
operations into complete chord groups before pushing the sequencer lane, as
required by the allocator compatibility gate above.

No sequencer source was changed in this step. The sequencer transaction lane
remains unpopulated, and the audio consumer remains disabled. This is a
specific timing-interface requirement for the producer implementation, not
evidence that sequencer staging or audible Rings playback is complete.


## Five-model polyphonic trigger audit (22 December 2026)

A second pass over the exact pinned `rings/dsp/part.cc` renderer confirms that
voice-local scratch is necessary but not sufficient for owner-aware chords:

- `Part::Process()` calls the single Part-wide `NoteFilter` once, then changes
  only `note_[active_voice_]` when the global `PerformanceState.strum` is set.
  The round-robin active voice is a legacy note allocator, not an owner-aware
  chord-group allocator.
- `RenderModalVoice()` injects its internal pulse only for
  `voice == active_voice_`; `RenderFMVoice()` triggers its internal envelope
  under the same condition; `RenderStringVoice()` triggers its Plucker under
  the same condition. A chord's pitches cannot be made simultaneously audible
  merely by writing several entries of `note_[]`.
- The active-voice choice also controls excitation-filter cutoff in
  `Part::Process()`. A refactor must distinguish a held/tailing voice from a
  voice receiving a new excitation; otherwise existing voices can be given
  the inactive cutoff or receive no trigger.
- String models flatten their per-note string bank as
  `voice + string * polyphony_`. Their LFO and string DSP objects are already
  distinct for each flattened slot, but the string-0-to-sympathetic-string
  feedback buffer must remain isolated to that note voice.
- FM Voice's envelope trigger is an event before its full-block `Process()`;
  Plucker's trigger similarly precedes its noise-buffer render. Both need
  sample-offset-aware, voice-local trigger cursors for nonzero events.
- Modal's resonator has an event-aware frequency primitive, but it does not
  itself solve group ownership, per-voice excitation, FM envelope triggering,
  Plucker triggering, or per-voice release state.

The current product host test proves that all five models can render finite,
non-silent two-voice output with the scratch overlay. It does **not** prove
that two independently owned notes are simultaneously triggered, that NOTE_OFF
releases only the matching owner, or that both voices retain and drain
independent tails. Those stronger properties remain acceptance tests, not
completed functionality.

The next DSP change must introduce one bounded per-block voice-event schedule
whose entries retain source, owner, note, velocity, operation kind, and sample
offset. Apply each complete chord group atomically to free, tail-drained voice
slots. Give every voice its own excitation and trigger state; process every
voice's stateful DSP continuously across the complete block (using
sample-positioned trigger/frequency primitives or bounded per-voice spans),
then accumulate OUT/AUX and run block-level post-processing once. Keep the
existing Part-level API as the compatibility path until this renderer has
same-offset chord, overlap, release isolation, tail-reuse, and all-five-model
regressions.

No live audio connection was made in this audit. The C ABI remains a link/test
boundary only; the audio ISR, mixer, boot sequence, Clouds path, and product
engine selector are unchanged.


## Clouds playback-mode ABI and measured buffer profile (2026-12-22)

The pinned Clouds revision exposes `PlaybackMode` values for Granular, Stretch, Looping Delay, and Spectral, plus `set_bypass(bool)`. The project C ABI now exposes stable matching selectors and a bypass flag in `ric_clouds_params_t`.

- Parameter snapshots remain coherent through the existing sequence-counter mailbox.
- Bypass is applied at the next audio block and returns the input unchanged.
- Playback-mode changes are staged in the mailbox and applied only by `ric_clouds_prepare()`, which must run from the main loop. Upstream `Prepare()` may clear and reconfigure substantial DSP state; it must never run in the audio interrupt.
- Invalid mode and bypass values are rejected before the mailbox changes.
- The ABI version is now `0x00010002`, including the independent reverb processor API and its reported static-state size.

The measured stereo memory profile uses a 106,432-byte large buffer (53,056-byte channel recording plus the pinned 53,376-byte workspace) and a 53,056-byte second channel buffer. The workspace preserves the full upstream diffuser, reverb, correlator, and pitch-shifter scratch requirements. Each channel provides two Spectral magnitude histories plus phase storage, one fewer magnitude history than the original 65,408-byte-per-channel profile. Recording capacity is approximately 0.829 seconds per channel at 32 kHz. This is an explicit memory/texture-depth compromise; no Clouds DSP algorithm or sample rate is changed.

The latest target two-slot link diagnostic (#51267102548), including the independent reverb node state and code, measured an image of 509,148 B, 63,500 B of 73,728 B ordinary RAM (10,228 B free), and 358,688 B of 368,640 B POOL (9,952 B free). POOL headroom is 1,760 B above the 8 KiB floor. The same run's strict Rings-only candidate measured 429,408 B image, 67,196 B RAM (6,532 B free), and 190,504 B POOL (178,136 B free). These are link/memory diagnostics only; the owner-stream bridge is not linked into this image, neither route is connected to live audio, and no firmware package was produced.

## Standalone reverb audit (2026-12-22)

A source audit found no independent FM-1 master reverb stage in `firmware/src/fx.c`, `audio.c`, `master.c`, or `voice.c`. `perform.c` explicitly describes the legacy delay/reverb throws as retired. The pinned Clouds processor contains internal reverb, but it remains inside the Clouds path and is bypassed with Clouds.

A separate four-line fixed-point stereo FDN prototype is implemented in `firmware/src/rings_stereo_reverb.c`, exposed through the Rings/Clouds C ABI, and included in the target link/memory diagnostic. Its state is statically allocated and initialized by `rings_clouds_abi.cc`; the C ABI exposes bounded parameter updates, interleaved signed-Q15 stereo processing, clear requests, and tail-active status. It has bounded feedback, damping and wet mix, a tail-preserving bypass, block-boundary parameter/clear handling, and constant-time tail status. Focused host tests pass.

The mixer audit confirms that `mix_block()` does not call the reverb API: the processor is still an independent node, not a live effect. The Rings stereo adapter currently stages its per-track dry result and does not yet consume optional Clouds output. Therefore the exact placement and format conversion for the required Rings → optional Clouds → reverb → stereo-output chain must be decided only after the Clouds output boundary is available; do not attach reverb to the pre-Clouds Rings buffers or apply it twice.

**Open integration requirement:** Rings → optional Clouds → independent reverb → stereo output is still not connected to the live audio graph. The prototype lacks final SIZE/DECAY UI mapping, patch persistence, target CPU timing and listening validation. Do not enable live routing until those gates and the audio consumer/producer ownership gates are satisfied.


## Producer branch re-audit (2026-12-22, `feature/marbles-midi-event-producer-v1`)

A fresh source-call-site inspection was made against the producer branch after the earlier 21 December audit. The current source has advanced in two areas, but the full transaction coverage gate remains closed:

- `seq.c` now contains physical-keyboard group staging call sites in the key-on/key-off paths, preserving the saved physical-key chord for release.
- `midi_control.c` now contains MIDI note-group staging in its note-on/note-off paths, plus the existing MIDI bulk-release staging.
- `seq.c` now calls `marbles_stage_control_event()`; under `FELUCCA_RIC_EVENT_STAGING`, it builds and appends a bounded Marbles trigger plan. The bridge preserves sample offsets and T1/T3 source identity. T2 remains the master clock and is not mapped as a Rings strum. The bridge explicitly flags nonzero offsets and multiple events as requiring an offset-aware Rings Part API.
- The inspected `seq.c` has no production call sites for `ric_rings_event_push_sequencer()` or `ric_rings_event_push_arp()`. The sequencer and ARP transaction lanes therefore remain unpopulated by the inspected producer paths.
- The staging call sites are guarded by `FELUCCA_RIC_EVENT_STAGING`. The inspected `tools/build.py` did not expose a corresponding build environment option, so this source audit alone does not establish that staging is enabled in a target firmware configuration.
- The Marbles bridge append helper validates a local pending transaction before assigning it back; its implementation copies the full transaction to a local object. The transaction host test bounds this object to 4,400 bytes. This stack cost must be resolved or explicitly budgeted before calling the helper from a real-time audio ISR.

This supersedes the earlier statement that the Marbles trigger bridge had no production call site, but it does not establish complete Marbles note generation, sequencer/ARP staging, or audible trigger delivery. The transaction still lacks complete source coverage and the Rings DSP still lacks the owner-aware note-group renderer. Do not enable the audio consumer or connect it to `mix_part()` on the strength of these producer call sites.

The audio workstream made no changes to producer-owned files. This section is an audit update only; all existing live-audio, boot, Clouds, reverb-routing, and device-validation gates remain unchanged.


## Post-audit branch refresh (22 December 2026)

The two parallel implementation branches advanced after the source-call-site
audit above. Their latest targeted host workflows are green, but the new
commits are test corrections rather than completion of the missing interfaces:

- Producer branch `feature/marbles-midi-event-producer-v1` is at
  `1bb760e9aed11d31d6aa45e00d00aaaca8bf5e48`. Its latest change removes an
  invalid extra queue-pop expectation from
  `tests/marbles_runtime_outputs_test.c`. Quick host tests passed in run
  [50973030937](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50973030937).
  This does not add sequencer/ARP transaction call sites or remove the
  `FELUCCA_RIC_EVENT_STAGING` build-activation and stack-copy concerns.

- Rings DSP branch `feature/rings-dsp-polyphony` is at
  `5ea91111ad7a530d9d8f29fe77ab886283080638`. Its latest changes correct
  the final-sample frequency-event continuity assertions in
  `tests/rings_resonator_frequency_event_test.cc`. The pinned Rings C++
  host harness passed in run
  [50972970857](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50972970857).
  This verifies the sample-positioned Modal frequency primitive only; it
  does not provide the owner-aware multi-note group renderer, independent
  per-voice NOTE_OFF, or tail-safe voice reuse.

- The audio branch remains at
  `adfa8e48363eb9f1025e698156b23acc269e3fb2`. Its focused reverb/audio
  host tests passed in run
  [50971494475](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50971494475).
  The standalone target reverb diagnostic remains the previously verified
  compile/link/resource-only path; no physical FM-1 timing or listening
  measurement is available.

No prerequisite has changed the live-audio decision: do not attach the
transaction timeline or reverb prototype to `mix_part()`, change boot
ordering, enable a product engine slot, or route Clouds/reverb into production
audio. Keep the current link-anchor-only DSP boot and dry-consumer boundary.


## Direct producer/mixer/boot source re-check (22 December 2026)

A fresh read of the current producer and audio branch files confirms the
following exact boundaries:

- `seq.c` has a production call from `marbles_emit_pending_event()` to
  `marbles_stage_control_event()`. The latter publishes X1/X2/X3/Y and
  T1/T2/T3 in the runtime output snapshot and, when
  `FELUCCA_RIC_EVENT_STAGING` is compiled in, builds and appends a bounded
  Marbles Rings trigger plan. Its trigger plan uses T1 and T3 at the event's
  sample offset. T2 remains a published clock pulse, not a Rings strum.
- The same source still shows no sequencer-owner or ARP-owner transaction
  push calls. The normal sequencer/ARP paths continue through their existing
  `seq_tick()`, `arp_step()`, and legacy note-owner dispatch; Marbles
  control/trigger publication is not equivalent to staging sequencer note
  groups.
- The Marbles transaction staging call remains behind
  `FELUCCA_RIC_EVENT_STAGING`. The current `tools/build.py` exposes
  `FELUCCA_RIC` and `FELUCCA_RIC_RINGS_ONLY` link modes, but no
  `FELUCCA_RIC_EVENT_STAGING` build option. Do not infer target activation
  from the source call site alone.
- The audio branch's `mix_part()` still calls the legacy
  `track_render()`, then applies the existing track effects/mix. It contains
  no validated transaction cursor, note-group allocation, or Rings C ABI
  consumer invocation.
- The normal `fm1_main()` path still calls only
  `ric_dsp_link_anchor()` for RIC link retention before the normal boot
  sequence; DSP construction/initialisation and audio consumption remain
  absent. The standalone benchmark boot paths remain separate from normal
  audio.

This confirms that the Marbles control bridge is present in source, while
complete sequencer/ARP note transaction coverage, a build-time activation
path, the owner-aware DSP renderer, and the audio consumer remain separate
unmet requirements. No producer, DSP, mixer, or boot source was changed by
this audit. Keep the live audio gate closed.


## Producer/consumer transaction ABI drift (22 December 2026)

The transaction header currently differs between the audio and producer
feature branches. The audio branch copy
(`firmware/src/rings_event_transaction.h`, blob
`8280246dc20a6c0142d919cb98b2b23e35f89810`) defines
`RIC_RINGS_STRUM_T1 = 1` and `RIC_RINGS_STRUM_T2 = 2`. The producer branch
copy (blob `f014de61be753816fd203c454e2600eb72367266`) defines
`RIC_RINGS_STRUM_T1 = 1` and `RIC_RINGS_STRUM_T3 = 2`. Both copies use the
same underlying trigger-mask field and validation pattern, so this is a
semantic ABI mismatch: a producer T3 event would be interpreted by the audio
branch as T2.

The producer source explicitly documents and builds its second Marbles trigger
from T3; T2 is the master-clock pulse and must not become a Rings strum.
Therefore the producer header is the current source of truth for trigger
identity. Do not integrate these branch snapshots or enable the consumer until
the transaction header is reconciled and the consumer's trigger tests assert
T1/T3 identity. This audit records the mismatch only; it does not change the
shared transaction header or producer-owned source.


## Trigger ABI reconciliation (22 December 2026)

The audio branch transaction header has now been aligned with the producer
branch's current Marbles trigger identity: `RIC_RINGS_STRUM_T1 = 1` and
`RIC_RINGS_STRUM_T3 = 2`. The former audio-side T2 name was removed from
the transaction enum and its validation masks. The coalescer and its host
regressions now describe and exercise T1/T3, including same-offset coalescing,
reverse source order, and preservation of distinct sample offsets. The
transaction tests use the same T1/T3 names.

This is an audio-branch compatibility correction only. It does not change the
producer branch or the separate `feature/marbles-complete-generator`
snapshot, which must be reconciled before that branch is integrated. Since
T2 is not a Rings trigger in the producer contract, the T1/T3 bit mask is
interpreted only as those two trigger sources at this boundary; T2 remains a
clock output upstream and must not be staged as a Rings strum.

The correction does not close the larger integration gates: sequencer and ARP
note-group staging is incomplete, event staging lacks a target build option,
the owner-aware five-model DSP renderer is not complete, and the consumer is
not called by the live mixer. No live audio, boot, Clouds, or reverb routing
was enabled by this change.


## Atomic command-batch compatibility handoff (2026-12-22)

The audio-branch transaction adapter now emits the same indivisible command
batch metadata as the DSP branch:

- `batch_kind` distinguishes note-group, strum, release-all and MIDI bulk
  release actions.
- `batch_index` and `batch_count` identify every member of one action.
- All members of a chord NOTE_ON/OFF/RETRIGGER share the original sample
  offset, owner and source, and are emitted as one complete batch.
- Release-all and MIDI bulk-release are likewise one same-sample action batch;
  T1/T3 strum remains a one-command batch.
- `ConsumeTransaction()` preflights the complete validated transaction and
  commits allocator, cursor and output only after all actions and output
  capacity are proven acceptable.

This makes the Chat 3 adapter's command representation compatible with the
DSP branch's atomic-batch contract. It does **not** make the DSP renderer
available: the lane schedule/cursor and Part-level owner-aware renderer remain
separate integration gates. The audio consumer must not render between members
of a batch, and must reject malformed/incomplete batch metadata without
advancing its cursor or mutating DSP state. The product strum mask is T1/T3;
T2 remains master-clock-only.

The focused C++ consumer regression is now part of
`.github/workflows/rings-audio-host-tests.yml`. It checks chord batch
membership, release-all and MIDI-release batch identity, plus whole-transaction
capacity and semantic failure atomicity.


The audio branch also carries the bounded DSP-branch lane dispatcher and
sample cursor APIs:

- `BuildLaneCommandSchedule()` validates batch metadata and builds per-lane,
  global-strum and stable merged command views without changing the input.
- `InitLaneCommandCursor()` validates block offsets before rendering begins.
- `ConsumeLaneCommandBatchAtSample()` returns every member of one action
  together; insufficient capacity, incomplete metadata or a skipped event
  fails without advancing the cursor.
- The dispatcher rejects partial chord batches, mixed-owner note-group
  batches, duplicate voice assignments within a chord, invalid lane indices
  and malformed strum commands.

These are now compiled by the focused audio host workflow alongside the
transaction adapter tests. They establish a validated adapter/schedule/cursor
handoff only; they do not invoke any Rings DSP model and are not a live audio
consumer.


## Historical DSP owner-renderer handoff review (2026-12-23; superseded by the published owner-command interface below)

The DSP workstream has now published an additive production-side C++ entry point on
`feature/rings-dsp-polyphony`:

```cpp
bool Part::ProcessWithVoiceCommands(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    const ric::rings_event::LaneCommandSchedule& schedule);
double Part::VoiceTailEnergy(int32_t voice) const;
bool Part::VoiceTailDrained(int32_t voice) const;
```

The pinned-DSP host regression reports owner-addressed NOTE_ON/OFF/RETRIGGER,
polyphony-two overlapping lane output, independent release/retrigger, malformed
schedule atomicity, lane-local reset, and natural tail drain for all five retained
models. The DSP workstream reports host harness run #915 passed and PI32v2
compile-only run #22 passed for both normal float-delay and separate compact-delay
diagnostic configurations. The float-delay Part grows by 420 bytes versus the
untouched upstream Part (110,872 B versus 110,452 B); compact-delay size is
diagnostic only.

This closes the previous *DSP algorithm/API* blocker for owner-addressed note
groups, but it does not yet create a usable FM-1 audio-side call boundary. The
current exported Rings C ABI and `ric_rings_stream_ops_t.process` still accept
only the legacy sample-positioned T1/T3 strum-event array. They do not accept a
`LaneCommandSchedule`, nor expose the new Part tail queries. Chat 3 must not
cast or reinterpret the owner-command schedule as strum events, add a guessed
function pointer, or route it through the old ABI.

Two DSP limitations remain explicit in the owner-renderer contract:

- Global T1/T3 STRUM commands are rejected. Chat 2 must expand each trigger at
  its sample into a lane-addressed one-shot NOTE_ON followed by NOTE_OFF, using
  the shared allocator and its deliberate-steal marker. Until that producer
  behaviour is verified in production call sites, keep T1/T3 audio delivery
  disabled.
- `reset_before_note_on` currently resets the selected lane at the start of its
  containing DSP block, not at the event sample. This can truncate the stolen
  tail early. Do not describe this as sample-exact reset; require a later DSP
  correction or an explicit accepted policy before enabling deliberate steals.

The next audio integration step is therefore an additive, bounded C/C++ bridge
from the validated FM-1 transaction/command schedule to the real Part method,
with explicit object lifetime, input/output buffer ownership, block-size/rate
mapping, and tail-query handoff. It must be implemented only after the bridge's
linkage and generated-source ownership are agreed with Chat 1. The bridge must
keep the current CPU1-only policy, preserve independent OUT/AUX, call the Part
once per DSP block, and report drained lanes to the allocator only after
`VoiceTailDrained()` confirms them. It must not activate normal boot or replace
legacy audible dispatch as part of this preparatory step.

No live audio path, boot ordering, CPU2 routing, mixer, or exported C ABI was
changed by this review.

## Published owner-command renderer interface (2026-12-23)

Chat 1 has now published the production owner-addressed renderer on
`feature/rings-dsp-polyphony`. Chat 3 has ported its implementation and
supporting DSP overlays into the audio-consumer branch without replacing the
stereo reverb, Clouds, or existing stream-bridge work.

The additive C ABI is now:

- `ric_rings_process_voice_commands(..., const ric_rings_voice_command_t*, count)`
  for bounded, owner-addressed NOTE_ON, NOTE_OFF, and RETRIGGER commands;
- `ric_rings_voice_tail_energy(voice, &energy)` and
  `ric_rings_voice_tail_drained(voice, &drained)` for per-lane lifetime queries;
- fixed 16-byte `ric_rings_voice_command_t` records, including sample offset,
  owner/source, voice/note/velocity, batch metadata, and reset marker;
- ABI version `0x00010003`.

The current production owner-command C ABI accepts `reset_before_note_on`
only on NOTE_ON and applies the reset at that command's exact sample. The
pinned owner-renderer tests cover all five retained models; String LFO phase
and lane-local random state continue across a lane steal.

The generated target DSP compile chain includes the owner renderer, lane
reset, sample-positioned String frequency events, FM Voice event handling,
per-voice scratch, and production tail-energy overlays. The
`rings_owner_stream_bridge.h` `OwnerStreamProcess()` consumer now binds the
validated transaction to this owner-command C ABI and is covered by the
pinned host harness, including the real Rings C ABI. It remains disconnected
from `mix_part()`, CPU2, boot, and the live audio path.

The FM-1 sample domain is established by source inspection: Chat 2's
`events_block(n)` initialises the transaction with `block_samples = n`;
Marbles control events retain `sample_offset` and compute their FM-1 timestamp
as `sample_offset * 544` cycles, matching the rate adapter's
`24,000,000 / 544` FM-1 sample-rate definition. Transaction offsets are
therefore FM-1 input-block frame offsets; the stream bridge must map them
through `ric_rate_event_frame()` exactly once.

Chat 3 now has an additive `rings_event_abi_adapter.h` preflight adapter. It
uses the shared owner allocator, preserves indivisible batch metadata, and
translates complete note-group, RELEASE_ALL, and MIDI bulk-release actions
into the public 16-byte ABI. Its caller-owned scratch is one 64-command ABI
buffer (not a large automatic schedule); both passes must succeed before
cursor/allocator state is committed. It deliberately rejects raw global STRUM actions; reset markers are
validated as NOTE_ON-only and applied at their exact sample by the production
renderer. Focused host tests passed on the owner-ABI adapter, including chord
ON/OFF voice identity and failure atomicity.

The producer integration gate is resolved on Chat 2 HEAD
`127ebc1b481d2c5aabaa8e7e42db13eb0bff3f24`: standard sequencer and ARP
owner-group staging are present, and Marbles T1/T3 triggers are expanded into
separate same-sample owner-paired NOTE_ON/OFF groups. Quick Host Tests #388
passed on that exact producer HEAD. The owner-command stream adapter continues
to reject raw global STRUM actions because the producer no longer needs to
send them for Marbles trigger delivery. Production Rings audio remains
disabled until the independent mixer/boot, memory, Clouds/reverb, CPU timing,
and hardware gates are satisfied.


## Owner-renderer reset and tail-drain hand-off

The production owner-command C ABI accepts lane-addressed commands with their
original sample offsets. A `reset_before_note_on` marker is valid only on a
NOTE_ON; the renderer applies it at that command's exact sample, not at the
start of the 24-frame render chunk. Duplicate reset markers for one lane in a
chunk are rejected before output, allocator, or DSP state is mutated.

The renderer keeps String modulation LFO phase continuous through a steal and
maintains an independent persistent random stream for each lane. A reset clears
the selected lane's model-specific resonator/excitation history without
restarting the String control LFO or perturbing another lane's random sequence.

After a successful render, the consumer may call
`GroupAllocatorMarkDspDrainedLanes()`. It queries
`ric_rings_voice_tail_drained()` for each released lane with a live tail and
calls `GroupAllocatorMarkTailDrained()` only for lanes the production DSP
explicitly reports drained. A failed DSP query leaves allocator tail state
unchanged. Global STRUM is never passed to the renderer: Chat 2 expands T1/T3
into lane-addressed NOTE_ON and same-sample NOTE_OFF commands.


## Transaction-to-owner streaming bridge

`OwnerStreamProcess()` consumes one already-validated transaction per FM-1
input block. It converts each command's original input-block sample offset to
an absolute Rings-rate frame exactly once, retains events that fall beyond the
current converted block because of FIR group delay, and dispatches each fixed
24-frame chunk with the original command offsets translated to chunk-local
sample offsets. It does not split chunks at event boundaries, so all reset
markers in one chunk reach the renderer together and duplicate same-lane
markers are rejected atomically. Same-sample chord batches remain contiguous
and ordered. The Strummer still runs once per complete input block, but its
block-level global strum flag is cleared before owner rendering; global STRUM
transaction actions fail preflight.

Released-lane reuse is gated by `ric_rings_voice_tail_drained()` through
`GroupAllocatorMarkDspDrainedLanes()`. Tail queries are deferred while
sample-mapped commands remain pending, so allocator ownership and DSP command
delivery cannot be mistaken for being at the same sample-time frontier.

The persistent `OwnerStream` footprint has been measured under the actual
PI32v2 target ABI by a compile-only ELF symbol probe (#51267102529): **5,460
bytes**. This includes both rate converters, the 128-entry pending command
queue, bounded relative event offsets stored in the command sample-offset
field, and the scratch/exciter union. The consumer reuses its Rings output
buffers for the downsampled FM return, and its mono exciter converter stores
one FIR history rather than duplicate stereo histories. The probe object is
not linked into firmware. Against the latest two-slot link's 10,228 B free
ordinary RAM, one static OwnerStream would project to 4,768 B free—only 672 B
above the 4 KiB reserve, before any further integration state. This is a
significant reduction from the initial 8,488-byte host estimate, but the margin
remains narrow and must be confirmed by a real linked diagnostic when the
consumer is integrated. The two-slot POOL margin remains only 1,760 B above
its 8 KiB floor.

The owner streaming bridge is host-tested but is not wired into boot or the
production mixer; live audio activation remains gated on the separate producer
and audio-routing hand-offs.


## CPU1 mixer-adapter audit (2026-12-23)

This section supersedes older statements above that the owner-command consumer
or producer transaction interface was not yet available. The current
feature-branch source has a host-tested `OwnerStreamProcess()` consumer, and
Chat 2's current producer branch stages standard sequencer/ARP note groups plus
Marbles T1/T3 trigger plans into the validated per-block transaction. The
Marbles helper deliberately does not call Strummer or Rings itself; its output
is represented as owner-addressed note-group actions for the downstream
consumer. T2 remains master-clock-only.

### Verified call order and core ownership

- `audio.c::audio_block()` calls `mix_block()`.
- `fx.c::mix_block()` clears the stereo accumulators, calls
  `events_block(n)`, then dispatches part rendering.
- `fx.c::mix_part()` is the existing part-level processing seam and currently
  calls legacy `track_render()`.
- In the CPU2 configuration, the RIC live-part mask excludes the Rings live
  slot from `c1_parts()`; the Rings consumer, converter, DSP state and tail
  feedback must therefore stay on CPU1. Do not add a second CPU2 renderer or
  allow both cores to consume the same transaction.
- The producer transaction is complete before `mix_part()` starts, so there
  is no need to move transaction construction into the audio consumer.

### Why a direct track_render replacement is not a valid adapter

`OwnerStreamProcess()` returns a full FM-1 block of floating-point OUT and AUX
samples in separate buffers. The legacy mixer path expects one integer mono
part buffer, then applies its established part lifecycle and processing:
DIST/insert, mute, pan, optional spread, peak accounting and stereo accumulation.
The spread path also depends on the legacy renderer's separate spread scratch.
Calling the owner consumer and then calling `track_render()` would render the
Rings part twice and mutate two independent state machines; replacing the call
without a complete adapter would skip existing part lifecycle work.

The following are consequently hard adapter requirements, not implementation
choices that may be guessed:

1. **Single renderer:** select the owner consumer for the Rings slot and do not
   also invoke legacy `track_render()` for that slot. Other tracks retain their
   current renderer and CPU scheduling.
2. **Output semantics:** establish from the pinned Rings Part implementation
   what OUT and AUX represent in each supported model/polyphony mode. Keep
   both legs independent until their product routing is specified; do not
   assume AUX is a stereo right channel, a side signal, or disposable.
3. **Numeric conversion:** measure native OUT/AUX peaks for all five models
   and define one explicit float-to-integer headroom/scaling policy before
   feeding the firmware mixer. Finite-output tests alone do not establish the
   correct full-scale mapping or clipping margin.
4. **Stereo/effects policy:** define how OUT/AUX pass through the product's
   track level, pan, mute, DIST/insert and final stereo accumulation without
   folding away a native output leg or applying the mono spread transform twice.
   Reverb remains downstream of Rings/optional Clouds as a stereo effect.
5. **Part lifecycle:** preserve modulation snapshot/update boundaries, track
   LFO advancement, peak reporting and post-note effect-tail processing without
   advancing a legacy voice renderer. Tail lifetime for Rings voices remains
   DSP-query-driven; insert/reverb tails must not be confused with resonator
   voice ownership.
6. **Persistent state and bounded storage:** keep `OwnerStream`, rate
   converters, pending FIR events, performance/patch snapshots and output
   scratch in persistent bounded storage. No heap allocation or large automatic
   transaction copy is acceptable in the audio ISR.
7. **Failure policy:** on invalid transaction, adapter capacity failure or DSP
   error, do not partially mix stale/uninitialised output. Define a deterministic
   release/silence fail-closed path and preserve transaction/allocator atomicity.

### Current decision

No production mixer or boot changes are made by this audit. The next safe
implementation is a host-only mixer-adapter contract/test fixture that proves
the chosen OUT/AUX mapping, numeric conversion, existing track controls and
failure behaviour against synthetic buffers. It must not call the production
consumer from `mix_part()`, alter boot ordering, or activate the Rings slot.
Native output semantics and target headroom must be measured before choosing
the mapping/scaling constants. Live-path connection still requires the user's
separate explicit approval.


## Verified Rings OUT/AUX semantics (source audit, 2026-12-23)

The owner-renderer implementation in `tools/apply_rings_part_owner_renderer.py`
establishes that OUT and AUX are the two final stereo accumulators, not
independent mono dry/wet or exciter/resonator buses:

- At polyphony 1, each lane's resonator `out_buffer_` is accumulated into
  OUT and its `aux_buffer_` is accumulated into AUX. The two native resonator
  output legs therefore remain distinct stereo channels.
- At polyphony greater than 1, the renderer first forms each voice's
  difference signal `out_buffer_ - aux_buffer_`, then routes even-indexed
  voices to OUT and odd-indexed voices to AUX. This is the product's
  voice-alternating stereo spread. It is not a request for the FM-1 mixer to
  re-pan each leg independently.
- The Rings Part limiter is applied to the completed OUT/AUX pair using the
  selected model's `model_gains_[model_]` value before the C ABI returns.
- For Sympathetic String variants, the first string's difference signal is
  also used internally as feedback into the sympathetic resonator input. That
  internal feedback path is not an external mixer bus.

Consequently the adapter must treat returned OUT/AUX as an already-formed
stereo pair and must not apply the legacy mono spread transform again. The
existing per-track pan/level/mute/effect controls still need an explicit
stereo-aware policy. This audit does **not** establish the numeric relationship
between the limiter output and the FM-1 integer mixer full scale; float-to-int
gain/headroom still requires measurement and a separately tested conversion
policy. The external pinned Rings submodule source is not present as ordinary
repository files in the GitHub contents view, so this conclusion is grounded
in the checked-in owner-renderer overlay, not a fresh independent read of the
upstream submodule's internal implementation.


## Host-only final stereo peak measurement (2026-12-23)

A TEST-only overlay, `tools/apply_rings_owner_output_peak_diagnostics.py`, now records the peak absolute sample of the final OUT and AUX channels **after** the owner renderer's Part limiter. It exposes only host-test accessors; no production ABI, target storage, or audio path is changed. `tests/rings_owner_output_peak_test.cc` exercises the real owner renderer for all five retained models at polyphony 1, 2, and 4, across 64 consecutive render blocks and two valid patch profiles. The test checks that each reported peak exactly matches the final post-limiter channel buffers and prints the observed maxima for CI logs.

The earlier `tools/apply_rings_voice_peak_diagnostics.py` runs before the owner-renderer overlay and measures individual resonator output buffers in the legacy Part processing path. Those per-voice values are **not** a measurement of the final owner-rendered OUT/AUX pair and must not be used as float-to-FM-1 calibration evidence. The new post-limiter measurement is the correct Rings-side observation point, but it still does not prove the conversion factor: the native FM-1 engine's integer part-buffer reference level and headroom need an equivalent controlled measurement. Keep `RIC_RINGS_FLOAT_TO_FM1_SCALE` provisional and the adapter disconnected until both sides are compared under matching signal conditions.


## FM-1 reference level and performance mute audit (23 December 2026)

The provisional 24,000 float conversion multiplier is now grounded in the pinned
Felucca-Engines submodule used by this feature branch
(`firmware/engines` gitlink
`1fa016b9702a76e2767b2bd9f108333f7c46e592`):

- `src/dsp.c` defines `VOICE_FS 24000`. Its documented convention is that
  a full-scale Q15 oscillator at Q15 amplitude 32767 contributes 24,000
  integer units to the per-voice render buffer. `voice_amp()` applies that
  scale to each engine voice.
- The host's `track_render()` adds those voice outputs into the part buffer.
  In `fx.c::mix_part()`, both the mono and SPREAD paths apply the existing
  pre-level shift `b >> 2`; the default Q12 part level is 4096, so a
  full-scale single legacy voice contributes approximately 6,000 units at
  the post-shift part-mix boundary (before pan and master processing).
- The Rings adapter converts normalized float OUT/AUX with 24,000, then its
  stereo mixer applies the same `>> 2` and Q12 level operation. Therefore
  24,000 is the correct *pre-shift* conversion scale for this shared boundary;
  it is not a claim that the final part-mix signal should be 24,000.

The sustained deterministic Rings measurement's largest AUX peak
(0.924234748) converts to about 22,182 pre-shift units, or about 5,545 after
the shared shift. This is close to the legacy single-voice 6,000 reference
under the same nominal part-level convention. The observation remains a
specific test-stimulus result, not a worst-case bound or proof of all patch
headroom. Keep the conversion constant named/documented as the legacy
`VOICE_FS` mapping; do not infer additional gain from this comparison.

The existing ramped performance mute is callable from the mixer translation
unit: `fx.c` includes `perform.c` before `mix_part()`, and the static
`perf_mute_stereo()` helper is therefore in scope there. It checks the
per-track `pf.mute` mask, advances the existing `pf.mg[k]` ramp once, and
applies the same gain to OUT and AUX before storing the updated ramp. Its
intended insertion point is after any stereo-aware track insert and before
track level/pan, matching the legacy mono mute ordering. The current stereo
adapter still has a boolean hard-mute parameter and combines conversion with
level/pan, so it cannot yet call this helper at the correct stage without
splitting those operations. No call site or production wiring was added.

DIST and INSERT remain unresolved for a native stereo pair. Legacy
`track_dist()` and `track_insert()` consume one mono part buffer; INSERT
also owns mono per-track filter/delay state. Applying either to OUT and AUX
without a defined stereo topology and appropriate state would invent a
policy and risk collapsing or altering Rings' native stereo image. Preserve
OUT/AUX as independent channels; design a deliberate stereo-aware effect
stage before enabling the consumer. Reverb remains downstream of the Rings
stereo pair.


## Approved stereo DIST/INSERT topology (23 December 2026)

The existing `mix_spread()` path provides a native precedent for processing a
stereo voice pair with mono per-track effects: it forms a mono sum and a side
difference, runs DIST/INSERT on the mono sum, leaves the side difference dry,
and applies the same ramped mute to both components before stereo reconstruction.

For Rings OUT/AUX, the proposed equivalent is:

1. Treat OUT and AUX as the already-formed left/right pair. Derive a bounded
   mid/sum component `mid = OUT + AUX` and side/difference component
   `side = OUT - AUX` using widened intermediate arithmetic.
2. Run the existing per-track DIST and INSERT state once on `mid`; leave
   `side` untouched by those mono effects. This preserves the native Rings
   stereo difference and avoids inventing a second set of insert states.
3. Apply one existing ramped mute gain to both `mid` and `side` (the
   `perf_mute_sd()` pattern), then reconstruct left/right from their
   half-sum/half-difference.
4. Apply track level and balance pan after reconstruction. Do not apply
   legacy `P_SPRD` voice-spread offsets: OUT/AUX are already stereo.
5. Keep reverb downstream of the reconstructed stereo pair.

This policy was explicitly approved by the user in response to Chat 3's
recommendation. It follows the existing spread mixer policy where mono effects
process the sum and the stereo side bypasses them. Approval covers the isolated
host-tested adapter pipeline only; it does not authorize connecting the owner
consumer to the production mixer, boot path, or live audio.


## Host-tested stereo mid/side staging primitives (23 December 2026)

Added `firmware/src/rings_stereo_mid_side.h` with checked widened split
and reconstruction operations, plus ordered optional callbacks: a mono
insert callback receives MID only, then a shared-mute callback receives both
MID and SIDE. The callback order is fixed. Overflow and alias checks happen
before scratch/output mutation.

Added `ric_rings_render_mix_stereo_mid_side()` to
`firmware/src/rings_stereo_render.h`. It converts float OUT/AUX using the
native 24,000 scale, builds MID/SIDE, runs mono-insert then shared-mute
callbacks, reconstructs OUT/AUX, and applies the existing Q12 level and
balance-pan law once. It rejects overlapping buffers and invalid float input
before changing the master accumulators.

The focused C11 host test covers exact round-trip, mono-only insert processing
with side preserved, one shared ramp applied to both components after insert,
callback ordering, complete float-to-mid/side-to-level/pan output, invalid
float rejection, and atomic overflow/alias rejection. It builds with
`-Wall -Wextra -Werror`.

`fx.c` now supplies mixer-owned callbacks that call the existing
`track_dist()` and `track_insert()` once on MID, then call the existing
`perf_mute_sd()` once on MID/SIDE when the track's mute ramp is active.
The unused `mix_rings_stereo_effects()` wrapper binds those callbacks to the
float-to-native render helper, uses the existing track level and pan values,
and accumulates into the stereo dry mix. It deliberately does not call legacy
voice spread or reverb.

The wrapper is marked unused and has no call site in `mix_part()`,
`OwnerStreamProcess()`, boot, or the live audio path. It now accepts a
`rings_active` indication from the future DSP caller and uses
`ric_rings_effect_tail_continue()` to mirror the legacy `mix_part()` tail
policy: a 64-block countdown after active audio when an INSERT is enabled
(63 silent blocks are processed before the zero-count stop), a 16-block
countdown when only DIST is active (15 silent blocks are processed), and
immediate stop when no effect is
configured. On the stop path, a faded INSERT whose type is now OFF is reset
with the same `ins_rest()` operation as the legacy mixer. The caller must
run `mod_begin()` before the Rings DSP block; this wrapper closes the
modulation tick with `mod_end()` on both continuation and stop paths.

The policy helper is covered by focused C11 tests for active-tail refresh,
both countdown lengths, and the no-effect early stop. A separate stateful
callback test verifies that a zero Rings block can still pass through an
insert callback and emit its pending tail. The actual `track_insert()` DSP
state remains mixer-owned and is not instantiated by that standalone test.
The wrapper is still unused; the caller's `rings_active` signal and production
tail lifecycle have not been wired or exercised in the live mixer. Reverb
remains downstream. Production consumer activation stays gated.

## Exact CPU1 part-dispatch seam audit (23 December 2026)

Source review of the current `fx.c` confirms the intended sequencing and the remaining implementation constraints:

- `mix_block()` clears the stereo accumulators, calls `events_block(n)` exactly once, then calls `perf_begin(n)` and dispatches `mix_part()` for the selected live tracks. The validated producer transaction is therefore complete before any part-level audio consumer begins.
- `mix_part()` calls `mod_begin(t)` before the legacy renderer. The unused `mix_rings_stereo_effects()` wrapper expects this modulation tick to be open and closes it with `mod_end(t)` on both its active and no-tail early-return paths. A future Rings branch must preserve exactly one `mod_begin`/`mod_end` pair per rendered block and must not also call `track_render()`.
- The safe special-case location is immediately after `mod_begin(t)` and before the legacy `T_SPREAD`/`track_render()` path. It must select only the Rings Track 1 slot, invoke `OwnerStreamProcess()` exactly once for the completed transaction, then pass its OUT/AUX result through `mix_rings_stereo_effects()`. It must return without falling through to legacy voice rendering or applying `P_SPRD` a second time.
- In the CPU2 build, Rings is CPU1-owned. The existing live-part split must continue to exclude the Rings slot from `c1_parts()`; neither CPU may concurrently consume the transaction or advance the Rings converter/allocator/DSP state. The special case must not create a CPU2 renderer.
- `OwnerStreamProcess()` transitions the shared transaction/workspace union only after complete transaction preflight/expansion and delayed-command retention. The stereo helper then reads the workspace OUT/AUX arrays. No transaction cursor or pointer may be retained across that transition.
- The current helper performs the approved MID-only DIST/INSERT, shared MID/SIDE mute, reconstruction and level/pan staging into the dry stereo accumulator. `mix_block()` then applies master scaling and `master_out()`. It does not call reverb. Optional Clouds and downstream reverb still need a separately specified and tested insertion point before live activation.

**Not yet authorised or implemented:** no `mix_part()` call site, boot construction, engine-ID-15 registration, reverb route, or live audio activation is added by this audit. Chat 2's project/preset/modulation compatibility review is now received and acknowledged; its response is recorded in \`docs/RINGS_FM1_PARAMETER_SCHEMA_PROPOSAL.md\`. The remaining schema gates are product/UI-owner decisions: whether MODEL/POLY are stepped modulation destinations, bounded E6/E7 storage ranges/scaling, and explicit versioned migration/default handling for old engine-15 projects/presets and dormant E1..E8 motion routes. The combined two-slot target link still has only 180 B RAM and 64 B POOL beyond the project reserves, so this seam must reuse existing storage and be followed by a fresh target link, stack-watermark and CPU timing measurements.

## Clouds and reverb lifecycle constraints (source audit, 2026-12-23)

The public C ABI and pinned implementation establish the following constraints for a future routing change. These are interface facts, not permission to activate the processors.

### Clouds

- Supported product modes remain Granular, Stretch, Looping Delay and Spectral (\`RIC_CLOUDS_MODE_*\`, values 0..3).
- \`ric_clouds_set_params()\` is a coherent snapshot handoff for the UI/main-loop writer and audio-block reader. The snapshot includes the nine float controls, freeze, playback mode and bypass.
- A playback-mode change is not applied merely by setting the parameter snapshot: \`ric_clouds_prepare()\` must be called from the main loop, because \`Prepare()\` may clear/reconfigure large DSP buffers and must never run in the audio interrupt.
- Bypass is applied at the next audio block. The integration must still respect the API's lifecycle and must not confuse bypass with destroying/reinitialising the processor.
- \`ric_clouds_process()\` consumes and produces interleaved signed 16-bit stereo frames. The caller must provide non-null input/output buffers and a frame count no greater than the pinned \`clouds::kMaxBlockSize\`. The function has no status return, so the caller must validate those preconditions before calling it.
- \`ric_clouds_process()\` and \`ric_clouds_prepare()\` are separate operations. Never call \`Prepare()\` from \`mix_part()\`, \`mix_block()\` or the audio ISR.

### Reverb

- The independent stereo reverb is a separate C ABI node, not the legacy Rings Part reverb member (the product overlay removes that member/model).
- \`ric_reverb_set_params()\` accepts bounded Q15 feedback, damping and mix controls plus bypass. The reverb implementation documents that bypass preserves and continues processing its running tail while selecting dry output.
- \`ric_reverb_process()\` consumes interleaved signed Q15 stereo input and writes interleaved signed Q15 stereo output; it returns a status code. Validate initialization, pointers and frame count at the integration boundary and handle a nonzero result without publishing partial/invalid output.
- \`ric_reverb_clear()\` queues a clear for the next process block; \`ric_reverb_tail_active()\` is intended for main-loop/status use, not the audio interrupt.
- The reverb state is separately constructed/initialised by the explicit \`ric_dsp_construct()\` / \`ric_dsp_init()\` lifecycle. Neither lifecycle call is currently part of normal boot, and neither processor is currently called by \`mix_block()\`.

### Routing and real-time boundary

- The intended product order remains Rings → optional/bypassable Clouds → stereo reverb → final stereo output. Do not route the dry Rings pair around Clouds when Clouds is enabled, and do not accidentally apply reverb twice (Clouds also has its own internal \`reverb\` parameter).
- \`audio.c::audio_block()\` calls \`mix_block()\` before the USB audio tap and then renders the metronome click. The click is intentionally dry. The existing \`mix_block()\` performs track summing and master processing; a future reverb insertion must explicitly define its position relative to that master stage and preserve the USB tap's existing signal contract.
- Clouds and reverb both expose interleaved int16 stereo interfaces, whereas the Rings consumer and FM-1 track accumulator use float OUT/AUX and int32 staging. A future adapter must define and test the exact conversion/headroom boundary and scratch-buffer lifetime; it must not add unmeasured static storage or large audio-ISR stack arrays.
- The current combined two-slot target link leaves only 180 B RAM and 64 B POOL above the required reserves. This source audit does not justify allocating additional ping-pong buffers or changing the current storage union. Any implementation must first demonstrate buffer reuse/lifetime safety and pass a fresh exact target link, stack watermark and CPU timing checks.

No production call site, boot lifecycle call, routing change, parameter mapping or buffer allocation is added by this section.

## Reverb process boundary details (source audit, 2026-12-23)

A closer read of \`rings_stereo_reverb.c\`, \`fx.c\` and \`audio.c\` refines the future insertion point:

- \`mix_block()\` does more than sum parts: it applies the master gain, \`perf_block()\` effects when active, and \`master_out()\` (speaker/output processing) before writing the interleaved stereo output buffer.
- \`audio_block()\` then calls \`mix_block(out, n)\`, optionally taps that same output to USB, applies the USB-fixed DAC adjustment if selected, samples the output scope, renders the metronome click, and finally expands samples to the DAC's 24-bit format.
- Therefore, if the agreed product policy is to have reverb affect all musical tracks (including drums) while keeping the metronome click dry, the natural existing seam is in \`audio_block()\` immediately after \`mix_block()\` and before \`uac_tap_q15()\`. At that seam the master/output processing has already happened. Reverb is consequently post-master, and USB receives the reverberated musical mix; click remains DAC-only and dry. This is a routing consequence to confirm against the product's desired master/USB semantics, not a change made here.
- The reverb processor accepts any frame count representable without stereo-byte-size overflow; unlike Clouds, it has no fixed DSP maximum-block constant. The caller should nevertheless pass only the actual audio block size and validate its output-buffer capacity.
- Exact in-place processing (\`input == output\`) is supported: each stereo input frame is read before its corresponding output samples are written. Any partial overlap between distinct input/output ranges is rejected before processing. A future adapter may reuse one interleaved buffer in place and avoid a second block buffer, provided the input is no longer needed after the call.
- \`ric_reverb_process()\` performs the complete four-line feedback network and tail accounting for every frame. It is O(frames) work in the audio interrupt; no target cycle measurement or worst-case timing proof is currently recorded. Do not infer real-time suitability from the host functional tests.

This audit adds no audio-block call, buffer or lifecycle change. The post-master insertion semantics and CPU timing remain explicit integration gates.

## Audio-block buffer and Clouds in-place audit (23 December 2026)

- The actual FM-1 path is `audio_block(out,n)` → `mix_block(out,n)` → USB tap (when feeding) → optional USB-fixed DAC gain → scope → metronome click → 24-bit expansion. `mix_block()` has already applied master gain and `master_out()` before returning. Therefore a reverb call placed after `mix_block()` is post-master; it affects the USB feed if inserted before the USB tap, while the click remains dry and DAC-only. This is a routing decision to confirm, not a current call site.
- The pinned upstream Clouds source is `pichenettes/eurorack` commit `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d`. Its normal non-bypass `GranularProcessor::Process(ShortFrame*, ShortFrame*, size)` first copies every input frame into its internal `in_` float array, completes processing into its internal `out_` array, and only then writes the output frames. This establishes exact input/output alias safety for the normal processing path. Its bypass branch directly copies input to output; do not rely on an overlapping-copy implementation detail for that branch—when product bypass is selected, the FM-1 wrapper can leave the dry buffer untouched and skip the Clouds call.
- The C ABI wrapper `ric_clouds_process()` is void and silently returns when DSP is not initialised, either pointer is null, or frames exceed `clouds::kMaxBlockSize`. The future caller must preflight lifecycle, pointers, capacity and frame bound; a return from the wrapper cannot confirm that processing occurred. `ric_clouds_prepare()` remains main-loop-only because it can reconfigure/clear the large buffers.
- A memory-saving candidate exists without adding static storage: the current per-half `int32_t` interleaved output region has enough byte capacity to compact one block of stereo Q15 samples in place, run Clouds and reverb in the compact region, then expand back to the original `int32_t` layout (expansion must run backwards). Reverb already explicitly supports exact in-place operation. Clouds exact alias is source-supported for its normal processing path as above. This is only a proposed adapter technique: it still needs a focused overlap/round-trip test, saturation and endian/alignment checks, a verified FM-1 block-frame bound against Clouds' maximum, and a target CPU measurement. It is not implemented or approved for production routing.
- No new buffers, storage, lifecycle calls, mixer dispatch, tests or target workflows were added by this audit. The target RAM/POOL margin remains the previous diagnostic only (4,276 B RAM / 8,256 B POOL free); no new link or timing result is claimed.

## FM-1 audio-block size cross-check and scratch-conversion caveats (23 December 2026)

- The live ALNK0 ISR in `firmware/src/audio.c` iterates `b = 0; b < HALF_FRAMES; b += CTL` and calls `audio_block(o + 2*b, CTL)`. `firmware/src/core.h` defines `HALF_FRAMES = 128`; `firmware/src/voice.c` contains `_Static_assert(CTL == 32, ...)`. Thus the current audio consumer's maximum call is exactly 32 stereo frames, four calls per 128-frame DMA half. The pinned Clouds `clouds/dsp/frame.h` at `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d` defines `clouds::kMaxBlockSize = 32`. The current FM-1 block size therefore exactly matches, but does not exceed, Clouds' limit. A future integration should retain a compile-time assertion at the consumer boundary so a later CTL change cannot silently invalidate this proof.
- Each `audio_block()` output region contains `2 * CTL` int32 words (256 bytes at CTL=32); interleaved stereo int16 requires 128 bytes. Capacity is sufficient for a compact representation within the same block region, without growing the DMA buffer or adding static storage.
- Capacity alone does not establish a safe implementation. The int32 mixer output is a wider accumulator and can exceed signed-Q15 range; packing to int16 must define explicit saturating conversion and its clipping consequences. Re-expansion must sign-extend each Q15 sample and run backwards so it cannot overwrite unread packed samples. Also review C/C++ effective-type/strict-aliasing and object-lifetime rules before treating the int32 DMA storage as an int16 array; a raw pointer cast is not accepted as proof. A memcpy-based or explicitly union-backed representation may be safer, but must be measured and tested on the target compiler.
- The compact path still needs focused tests for positive/negative saturation, exact endpoints, zero, odd/even sample positions, stereo ordering, round-trip sign extension, in-place Clouds/reverb aliasing, and untouched bytes outside the 128-byte packed region. Test the exact FM-1 CTL=32 boundary and reject larger blocks before calling Clouds.
- No production code, buffers, tests, or workflows were changed by this audit. No target CPU timing, stack watermark, or fresh memory link is claimed.


## Harbour overload isolation profile (24 December 2026)

The first Rings+Clouds Harbour package booted but failed to sustain real time: 0.66–0.68x at 240 MHz (147–162% load), then 0.95–0.96x at 160 MHz (104% load), with 396,587 dropped frames. The user also observed that Harbour control gestures produced no visible screen changes and no sound.

The source audit found that ric_audio_consumer_init() starts Granular Clouds with bypass disabled, and mix_part() advances the full Clouds processor on every successful Rings block, including silent Rings blocks. The firmware UI input/draw loop runs in the main loop while the audio ISR is overrunning its deadline. ISR overload is therefore a plausible common cause of both missing UI response and silence; the report does not prove the UI event path itself is disconnected.

A diagnostic-only build flag, FELUCCA_RIC_CLOUDS_DIAG_BYPASS=1, now makes the Harbour comparison package start with Clouds bypassed while retaining the Clouds processor, API and all four modes. The normal firmware default remains unchanged (flag absent means bypass off). This isolates Rings + master reverb from continuous Granular Clouds cost. It does not yet establish that the remaining path meets real-time deadlines.

Commits: ee073ca9 (build flag passthrough), f6f24cb4 (diagnostic startup bypass), ddb94f8f (Harbour comparison workflow and manifest). Workflow run #6 / 51496822303 was created but reported failure with zero jobs; no build artifact was produced and no build/test pass is claimed. Investigate the workflow dispatch/check-run state before asking the user to load another package.
