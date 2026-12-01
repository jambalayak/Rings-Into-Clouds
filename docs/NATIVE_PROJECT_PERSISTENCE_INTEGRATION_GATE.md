# Native Project Persistence Integration Gate

Status: **codec and storage seam tested; production project persistence not migrated**.

This checkpoint records the source-level audit before replacing the existing project and autosave paths. It is intentionally a gate, not a claim that native persistence is ready to ship.

## Verified current state

### Native format and storage seam

- The RICP v1 envelope and five required sections (Rings, Marbles, Clouds, Drums, Global) are implemented in `project_native.h` and `project_bundle.h`.
- The fixed payload is 929 bytes; the envelope is 945 bytes.
- `project_slot_store.h` validates the exact native envelope before using caller-owned staging memory and delegates writes to the existing A/B flash object.
- `tests/project_slot_store_test.c` exercises empty slots, native round-trip, rejection of a FUN10 payload without conversion, corruption rejection despite a valid outer flash CRC, failed writes, and undersized staging.
- The existing flash object payload limit is 3,840 bytes, so the 945-byte native envelope fits without changing the A/B sector layout.
- The focused native codec and slot tests passed in CI workflow `46430737219`.

These results establish the codec and generic storage boundary only. They do not establish that the firmware's project UI, runtime capture, autosave, or boot restore use RICP.

### Existing live persistence is still FUN

The production-facing code in `firmware/src/project.c` still uses the old project model:

- `project_save_as()` captures four legacy tracks with `project_capture()`, packs FUN data with `proj_pack()`, and writes `OBJ_PROJECT0 + slot`.
- `project_load()` reads the cached legacy record, falls back to `proj_fetch()`, imports FUN with `proj_import()`, and applies it with `project_restore_runtime()`.
- `project_rename()`, `project_erase()`, `project_info()`, and `persist_boot()` also operate on the legacy `project_store_t` cache and its FUN validation.
- `autosave_sig()` hashes all four legacy tracks and their FM6 patch records.
- `autosave_poll()` writes `proj_pack()` output to `OBJ_AUTOSAVE`.
- `autosave_boot()` restores through `proj_import()` and `project_restore_runtime()`.

The old format must not be retained as a hidden fallback. On the clean-break migration, old FUN records should be reported empty/invalid and must never be converted into native projects.


### Additional blocker found: song-chain configuration is absent from RICP

The five-section bundle does not yet preserve the project's song-chain arrangement. The live project model has a 16-row chain (chain_config_t, 84 bytes) whose rows select independent saved-project slots for the Rings and Drums lanes and specify repeat counts. The runtime projection is two-lane (chain_live_row_t), while the legacy FUN10 storage row remains four-lane for historical format reasons.

The native bundle currently contains no chain section and therefore cannot round-trip the song arrangement. This is a data-loss blocker, not an optional UI detail. Before production persistence migration, add a versioned native Song Chain section that stores only the two live lanes plus row count/repeats, validates slot references and silent-lane values, and maps explicitly to/from the legacy four-lane in-memory representation. Update the bundle size, section count, schema documentation, runtime capture/apply transaction and tests together. Do not silently drop the chain or copy the retired Tracks 2/3 lanes into the native format.

### Ordinary-firmware control state boundary

The Rings/Clouds project adapters now read and write a C-only control-state module included in the ordinary firmware. This state is main-loop-only; project capture/apply still requires stopped transport and audio-IRQ exclusion. It is deliberately not a concurrent ISR mailbox and does not make the DSP audio route active. The linked DSP ABI mailbox and the ordinary project-facing control state are separate boundaries; tests must exercise each explicitly.

## Production-link blocker

The native live bridge in `project.c` is conditional on `RIC_DSP_LINKED`. Without that define, both live capture and live apply are explicit stubs that return failure.

In `tools/build.py`, the define and pinned DSP object list are enabled only when `FELUCCA_RIC=1`. That mode is a diagnostic link: it links the full Rings/Clouds objects, deliberately uses `--noinhibit-exec` to retain a map when the stock buffers overflow SRAM, and reports memory accounting. It is not the ordinary production image.

Therefore, simply removing the conditional or setting `FELUCCA_RIC=1` in the release build would be unsafe.

## Runtime state is not yet a proven persistence source

The pinned C ABI currently has a parameter mailbox for Rings. `ric_rings_get_project_state()` reads that mailbox; it does not yet demonstrate that the live FM-1 Rings voice/runtime controls are mirrored into it. The ABI source also documents that the DSP objects are reserved and rooted but are not constructed, initialized, or processed by the normal audio path.

Clouds state likewise crosses its mailbox, but the production audio route is not connected. The Marbles codec stores its control model, PRNG state and sequence memory; integration must prove those are the actual live generator state and not merely a parallel model.

Before native save is enabled, every captured field must be sourced from the authoritative live state. Before native load is enabled, every decoded field must be applied to that same live state. A codec round-trip over test fixtures is not sufficient.

## Required integration sequence

1. **Make the production DSP/runtime footprint viable.** Link the required Rings/Clouds ABI into a normal target image without diagnostic linker overrides. Account for RAM, POOL, code size, stack, and audio-block deadline; do not count a memory-diagnostic ELF as a production build.
2. **Complete authoritative state synchronization.** Connect the FM-1 Rings controls/model/polyphony/bypass to the Rings mailbox in both directions. Connect Clouds controls/mode/bypass and Marbles controls/generator memory to their actual runtime owners. Prove capture reflects edits and playback changes, and apply changes what the running engines actually use.
3. **Make the whole-project runtime transaction production-capable.** Preserve stopped-transport and IRQ-exclusion requirements. Ensure validation happens before mutation, transient Marbles queues are reset only on load (not accidentally during capture), and failed apply cannot leave a partially changed project.
4. **Replace project-slot operations together.** Migrate save, load, rename, erase, empty-slot detection, project names/list metadata, RAM cache, and boot-time flash population to native bundle staging. Use the existing object IDs/A-B commit primitive only after the cache and UI no longer assume `project_store_t`.
5. **Replace autosave and boot restore together.** Hash only persistent native state; avoid treating volatile playback/clock progression as edits. Write the 945-byte RICP envelope to `OBJ_AUTOSAVE`; restore only a fully decoded native bundle. Reject all old FUN payloads without conversion.
6. **Retire the old model.** Remove FUN1..FUNA structs, pack/import/conversion paths, FM6 patch payloads, four-track project cache and obsolete compatibility tests only after the native transaction is connected and tested.
7. **Run failure-injection and target verification.** Test power loss at every A/B write phase, corrupt/short/legacy records, invalid section values, failed capture/apply, rename/erase, all four slots, autosave retry/wear policy, boot restore, and stopped/running transport. Run default and alternate host suites, production target link, memory checks and audio timing diagnostics.

## Acceptance criteria

- The normal production build includes the native runtime bridge without diagnostic linker overrides.
- Rings, Clouds, Marbles, Drums and Global save/load round-trip against authoritative runtime state.
- All four project slots and autosave use only the RICP envelope; FUN records are rejected and never imported.
- A failed or interrupted flash write leaves the previous valid A/B copy intact.
- Boot restore, project list/name display, rename, erase and autosave all agree on the same native state.
- The legacy FUN project model and FM6 project-patch storage have no remaining live references.
- Target RAM/POOL and audio timing have adequate measured margin before release.

## Safety boundary

Until all acceptance criteria pass, leave the existing project persistence path intact and do not advertise native save/load as active firmware functionality. Do not connect the live Rings-to-Clouds audio route as a side effect of this persistence work.


## CI regression evidence — Dec 1, run 736

The push workflow for commit `84cc19c` completed with failure: [run 736](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/46558049477).

Observed blockers from the job summary and logs:

- `Verify linked Rings C ABI state mailbox (host)` failed because `rings_clouds_abi_test` returned 20, the wrapper code for a nonzero `ric_project_runtime_adapter_test()` result. The test did not print that inner result, so the exact assertion is not yet identified. A diagnostic change now prints it; do not infer which assertion failed.
- The failure handler's ASan UI compile also reports missing generated `felucca_tables.h` in its include path. This diagnostic-step issue occurs after the first failure and is not evidence of a UI runtime failure.
- The optional `FELUCCA_RIC=1` linked image diagnostic reports image 581,932 B beyond the app-slot limit and POOL headroom 6,784 B below the 8,192 B minimum. This diagnostic build fails its resource gates; it must be resolved before any live Rings/Clouds route or target test firmware is considered.
- The lean `FELUCCA_SLICE=0` memory build completed successfully, but that does not make the linked RIC diagnostic pass.

The workflow's focused native codec tests and main host regression suite were skipped because the earlier ABI step failed. No chain adapter tests, full regression pass, or target image pass are claimed. Keep native chain staging disconnected from playback while these independent CI/resource failures are investigated.
