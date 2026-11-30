# Two-part runtime migration — source inventory

Status: source audit plus persistence-seam analysis. Native five-section codecs and bundle tests pass their focused CI stage; live runtime and persistence remain on the legacy implementation.

Audit basis: branch `rings-remove-fm6`, commit `9a0ecc420b45a36248f12a66bfb43aa2bdeec471`.

## Target invariants

- Exactly two live audio parts: part 0 is the single Rings instrument; part 1 is the dedicated eight-lane Drums engine.
- Marbles remains a sequencer / modulation source associated with Rings, not an audio part.
- Clouds remains a bypassable processor associated with Rings, not an audio part.
- Keep all five Rings resonator models and all four Clouds modes.
- No SLOOP/Felucca FUN project migration, old four-track layout, FM6 patch persistence, DIGITAL conversion, or legacy engine-ID compatibility.
- Do not alter audio DSP connections in this migration.
- Experimental installable firmware may be built for Harbor testing when useful; do not release or merge it. Audio DSP routing remains gated until integration and memory checks are satisfied.

## Confirmed four-part assumptions

| File | Current assumption | Required migration |
|---|---|---|
| `core.h` | `NPART=4`, `NTRK=NPART`; `NPART_LIVE=2` maps live Rings/Drums onto old project tracks 0 and 3; static assertion freezes FUN layout | Replace the bridge with native two-part runtime and independent native persistence dimensions. Remove legacy project mapping helpers after all callers are converted. |
| `engines.c` | Four-entry `TRK_DEF`; FM6 is engine 12; SLICE is optional engine 13; engine display list includes both | Set defaults for Rings + Drums only; remove FM6 and SLICE from registration and selection without disturbing Rings' own FM Voice model. |
| `seq.c` | MIDI grids, held-note tables, key tracking, stop/release, quantized recording and many loops sized/iterated by `NTRK` / `NPART`; a partial `project_live_part()` filter exists | Convert MIDI input, held notes, keyboard routing, arpeggiator and sequencing state to exactly two live parts. Keep song/transport timing correct. |
| `voice.c` | Voice budget and part loops use `NPART`; spread and bend state use `NTRK` | Make voice allocation, spread and bend state two-part, retaining the shared voice budget and Rings voice behaviour. |
| `mod.c` | Modulation work array sized by `NTRK`; second-core clear uses `C1_NP` | Resize and validate all modulation state against the two live parts; preserve Marbles modulation source/destination semantics. |
| `fx.c` | Insert and per-part cost arrays sized by `NTRK`; mixing and LFO loops iterate `NPART`; second-core masks use `NPART` | Restrict inserts, mix, LFO and core masks to Rings + Drums. Keep the existing audio graph and effect ordering unchanged. |
| `song_chain.c` | Song section stores timing and quantize for `NTRK`, while slot lanes are already `NPART_LIVE`; application loops still visit four tracks | Replace the mixed legacy/native layout with two-part song sections and test silent lanes, repetitions, stop/restore and slot transitions. |
| `ui.c`, `ui_input.c` | Many program-change, pattern, undo, confirmation and MIDI arrays use `NTRK`; some controls map through `NPART_LIVE`; DIGITAL-to-FM6 conversion remains in input path | Remove old track selection/mapping and conversion; make every visible track, program-change and input destination correspond to Rings or Drums only. |
| `editor.c` | Protocol sizes and replies advertise `NTRK`, three values per track, four-track song rows and engine/preset state | Define a new native two-part editor contract; no compatibility response fields for old four-track or FM6 patch editing. |
| `project.c` | FUN1..FUNA frozen structures, four-track arrays, FM6 packed patches, old drum migration and MIDI conversion | Replace as one coherent new native project implementation; do not trim fields from old serialized layouts. Add round-trip, malformed, checksum and unknown-version tests before switching load/save. |
| `main.c` | Power-on initialises all `NTRK` entries using four-entry `TRK_DEF` | Initialise only Rings and Drums with explicit native defaults. |
| `build.py`, `target_budget.py` | Generates FM6 patch header and includes FM6 render functions in target budget | Remove FM6 generator and budget entries only after source/build references are removed; update the measured budget from a successful new target build, not by guessing. |

## Safe implementation order

1. Keep the existing four-part runtime and legacy persistence intact while the native replacement is built alongside them; do not change NPART in isolation.
2. Native project envelope, all five section codecs and bundle round-trip tests are implemented. Focused CI now passes this stage (945-byte envelope, 929-byte payload).
3. Replace the live persistence seam in project.c: project_capture() snapshots all four legacy tracks and FM6 patches; project_restore_runtime() applies them under IRQ exclusion; project_save_as() and project_load() call the legacy FUN pack/import path; proj_fetch() and persist_boot() refill the four .noinit slots through st_load() / st_save(). Replace these as one coordinated change with native Rings/Marbles/Clouds/Drums/Global capture, staged decode, and A/B flash storage. The native 945-byte envelope fits the existing 3840-byte per-object ceiling, but the current slot and flash API do not make it a native format by themselves.
4. Before switching the live save/load path, write explicit adapters from actual runtime state into each codec state. Persist only user project state: exclude voices, active gates, DSP buffers/history, transport countdowns and other transient runtime state. Reset transient state safely after load.
5. Migrate song-chain and editor protocol to two parts; add focused host tests for every exposed slot, silent lane, step recording, MIDI route and section transition.
6. Migrate runtime arrays and loops in sequencing, voice, modulation, FX, UI and boot. Change shared part-count constants only after all consumers are migrated and tests pass.
7. Remove FM6 engine, runtime, UI, editor, preset and flash-storage paths; remove DIGITAL-to-FM6 conversion and its generated assets.
8. Remove SLICE engine, storage, UI and optional build paths separately, without deleting unrelated sample or ADPCM functionality.
9. Search the entire repository for stale FM6/MSFA, SLICE, FUN1..FUNA and four-part bridge references. Distinguish the retained Rings FM Voice model from the separate FM6 engine.
10. Run focused native persistence tests, full host regressions, target build, DSP compile checks, linker/memory diagnostics and (when meaningful) an experimental Harbor firmware build. Keep this branch isolated.

## Persistence seam findings (verified in project.c / storage.c)

- project_capture() currently snapshots song.g[], all NTRK parameter/step arrays, all four FM6 packed patches, motion state, MIDI channel map and legacy chain state.
- project_save_as() serializes that snapshot through proj_pack() into the FUN10-sized 3840-byte project_store_t, then calls st_save(OBJ_PROJECT0 + slot, ...) when flash is available.
- project_load() and proj_fetch() use proj_import() / proj_unpack() and old-format conversions before project_restore_runtime() mutates live state.
- project_restore_runtime() stops transport and applies globals, MIDI routing, all four tracks, FM6 patches and legacy defaults while the audio IRQ is excluded. The native replacement must preserve this atomic-apply discipline without importing old formats.
- persist_boot() currently fills four .noinit project slots from flash via st_load(). storage.c uses A/B 4 KiB sectors with a 256-byte header area and a 3840-byte maximum payload; the 945-byte native envelope fits comfortably.
- The existing A/B storage layer can remain as a low-level flash primitive, but the object payload and every capture/load/boot path must change together. Reusing OBJ_PROJECT0..3 is safe only as a deliberate clean break: old FUN payloads must be rejected, never imported or silently converted.
- Native codec tests are green, but they do not yet prove runtime adapters, flash slot behaviour, or load-time reset of transient DSP/transport state.

## Guardrails

- The old four-part `NPART/NTRK` arrangement is currently shared by runtime and persistence; it cannot be changed safely in a one-line edit.
- The current live-to-project bridge does not constitute the approved final architecture.
- Keep Rings, Marbles, Clouds and Drums state; remove only unrelated legacy synth and compatibility systems.
- Audio DSP routing changes remain gated until integration and memory checks pass. The user has authorised experimental installable firmware for Harbor testing when a meaningful, verified build is available; it must remain isolated and must not be released or merged.


## Native runtime adapter gate (verified 2026-11-30)

The native codecs are serialization components, not runtime engines. A field-name match is not sufficient evidence for an adapter.

- `engines.c` currently registers the legacy Felucca engine table (ANALOG through DRUM/NOISE, plus FM6 and optional SLICE/ADPCM). It does not register a Mutable Instruments Rings engine.
- The engine compilation unit includes `eng_drum.c`, but no Marbles runtime engine or Clouds processor runtime adapter. The separate pinned Rings/Clouds workflow checks are compile-only or memory-diagnostic stages; they do not establish a live audio route.
- The native Rings codec stores four normalized controls, a five-model selector, polyphony and bypass. Those values must be mapped to the actual Rings DSP's parameter/model/voice APIs, not guessed from the legacy track parameter array.
- The Marbles codec stores control values and deterministic sequencer state. It must be connected to a defined Marbles clock/trigger/random-output runtime interface before capture/restore can be considered complete.
- The Clouds codec stores nine controls, freeze, four playback modes, bypass and a quality profile. The current legacy `clouds_set_params`-style compile seam (if used) does not by itself prove mode/bypass/quality are applied to the live processor.
- Drums is the only one of the five native sections with a direct candidate in the current engine table, but its eight-lane project state still needs a field-by-field adapter to `eng_drum.c` plus sequencer step representation.

### Required next sequence

1. Define narrow runtime APIs for Rings, Marbles and Clouds from the pinned upstream source, including explicit init, capture, validate and apply operations. Keep those APIs separate from the legacy track engine until they can be integrated deliberately.
2. Add adapters that translate the real runtime APIs into the native codec state. Test defaults, every model/mode, boundary values, round-trip and transient reset on load.
3. Add the equivalent Drums adapter and a two-part project snapshot assembled from the four runtime components plus Global state.
4. Only after those tests pass, add a native flash-slot layer that validates the RICP envelope before accepting data and deliberately rejects every FUN1..FUNA payload. Then replace save, load, rename, erase, boot, song-chain and autosave paths together.
5. Keep the old runtime and save/load paths intact until the complete replacement passes host regressions and target memory checks. No partial `NPART` reduction or fake adapter.

This gate intentionally prevents a misleading milestone: passing codec tests and compiling upstream DSP sources is not yet a working Rings/Marbles/Clouds instrument.

### Rings project adapter — linked ABI verification (2026-11-30)

- The adapter is now exercised against the actual linked `rings_clouds_abi.cc` implementation and pinned upstream Rings sources, not only a mock ABI.
- The host test verifies default capture, direct ABI set/get, adapter capture/apply round-trips, invalid model/polyphony/non-finite parameter/bypass rejection, null pointers, and failure atomicity.
- CI run `46341099266` reached the host regression stage and printed `PASS: linked Rings C ABI capture/apply, validation, and failure atomicity`. The overall run still failed in unrelated legacy UI/editor regression checks; this does not validate live audio routing or a hardware audio path.
- Therefore the narrow Rings project-state adapter is verified against the real linked ABI. The next step is to inspect and document the actual Rings runtime ownership/lifecycle boundary before introducing any two-part snapshot or audio integration.

### HOME TRACKS forced-redraw correction (2026-11-30)

- CI run `46341099266` showed 7,254 sentinel pixels left untouched at the inter-row gap between the Rings and Drums rows. The lower-margin fill itself was present; the diagnostic's first untouched pixel was outside that margin.
- The forced HOME graph redraw previously repainted only the 2 px divider at the bottom of the 33 px inter-row gap. The remaining 31 px could retain stale framebuffer contents.
- Commit `e5ce21e` now repaints the full inter-row gap in both FLAT and LINE styles, retaining the divider/rule placement. This is a source change awaiting CI verification; do not mark the redraw regression fixed until the new run passes.

### Verification update — CI run 46342728224 (2026-11-30)

- The linked Rings C ABI state-mailbox host test passed, along with the target C/C++ ABI smoke probe, pinned Rings/Clouds target compilation, compact Rings delay-line host test, native project codec tests, full firmware regression build, and lean memory-diagnostic firmware build.
- The HOME TRACKS forced-redraw test now passes in FLAT, LINE and LARGE variants. The full inter-row gap repaint in commit `e5ce21e` resolves the 7,254-pixel sentinel failure.
- The host regression suite still reports exactly three editor regressions: the legacy editor undo-after-load patch restoration case and two FM6 editor cases (patch round-trip through project/user preset; FM6-only pages/recording automation). Keep these tests visible until the old FM6 editor path is actually removed and replaced; do not weaken them.
- Important test-scope correction: the linked ABI host test verifies project-state mailbox capture/apply and validation only. It does **not** call `ric_dsp_construct()` or `ric_dsp_init()`, and it does not process audio. A brief attempted lifecycle probe was reverted because the host link command intentionally omits the upstream DSP implementation objects; a future lifecycle test must link those objects explicitly.
- This run is therefore a successful target build and ABI/codec validation, but the overall CI conclusion remains failure due to the three legacy editor tests. No Harbor-installable artifact is being claimed from this run.

### Clouds spectral workspace correction — 2026-11-30

- The initial 32,768-byte channel buffer was too small for Spectral mode and caused a null dereference in upstream `STFT::Reset()`.
- A 49,088-byte channel fixed STFT initialisation but provided only one phase/texture slot. The 57,216-byte revision provided two slots but the linked host test still caught a null dereference in `FrameTransformation::StoreMagnitudes()`: upstream requires two magnitude textures plus a separate phase slot (three allocations total).
- The current mode-specific layout therefore uses 32,768 B per channel plus 43,008 B of shared diffuser/reverb/WSOLA workspace for normal modes (42,520 B allocated by upstream). Spectral uses 65,344 B per channel: 16,384 B FFT scratch + 24,576 B STFT analysis/synthesis + 24,384 B for two magnitude textures and phase arrays. Spectral skips normal-mode workspace initialisation. The large buffer is 75,776 B and the small buffer is 65,344 B: 141,120 B total.
- The upstream source overlay in `tools/check_upstream_dsp_compile.py` enforces the mode-specific allocation. The lifecycle test processes enough Spectral blocks to complete the first 1,024-sample STFT hop and then switches back to Granular.
- CI run `46346224333` verified the prior shared-workspace memory-only link, but its lifecycle test failed in `FrameTransformation::StoreMagnitudes()` due to insufficient texture slots. CI run `46346617913` is checking the two-slot revision; the three-allocation revision is awaiting verification.
- The earlier target firmware regression build and focused native project codec tests passed; the full host regression suite still failed in known legacy editor tests. Final runtime heap/stack headroom and full audio integration remain unverified; the audio graph is still not connected.


### Verification update — CI run 46388329289 (2026-11-30, branch HEAD 8793c2e2)

- The host runner executable-bit regression is fixed; `tests/run_tests.sh` runs in CI.
- The native project-slot boundary tests pass: native bundle save/load round-trip, rejection of legacy FUN10-sized payloads, rejection of a malformed RICP envelope even when the simulated flash record CRC is valid, failed flash-write handling, and undersized staging-buffer handling.
- The target ABI smoke test, pinned Rings/Clouds target compile, linked Rings C ABI mailbox test, linked Rings/Clouds DSP lifecycle test, rate/FIR/bounded-pipeline tests, compact Rings delay test, FM-1 regression build, focused native codecs, and ASan/UBSan diagnostic all pass in this run.
- The full host regression suite still fails exactly two FM6-specific UI assertions: project/user-preset patch round-trip, and FM6-only pages not recording automation. These are still live legacy code paths, not tests that can be removed independently.
- The native slot helper is not yet wired into `project.c`, `project_save_as()`, `project_load()`, or `persist_boot()`. Production save/load remains FUN10; the linked live-project capture/apply bridge is still gated and returns failure in the ordinary firmware image.
- The target DSP-retention diagnostic reports 58,304 B of 73,728 B RAM used (15,424 B free) and 359,184 B of 368,640 B POOL used (9,456 B free). It links DSP objects for size measurement but deliberately does not construct or process them. This is not proof of a live Rings-to-Clouds route or audio deadline performance.
- The next safe milestone is to complete production runtime capture/apply interfaces and prove the two-part project state can be staged without legacy track arrays. Only then should the native slot helper replace the FUN10 save/load/boot path. FM6 UI/preset/persistence removal follows as a coordinated runtime migration, with the two failing assertions replaced by Rings/Drums coverage.
