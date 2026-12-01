# Native Project Persistence Integration Gate

Status: **native codecs, storage seam, and empty-chain live bridge are tested; production project persistence is not migrated**.

This is a safety gate, not a claim that native save/load or the Rings-to-Clouds audio route is ready to ship.

## Verified native format and storage boundary

- RICP v1 contains eight required sections: Rings, Marbles, Clouds, Drums, Global, Song, Sequencing, and Motion.
- The fixed payload is 2,112 bytes; the 16-byte envelope makes the complete record 2,128 bytes.
- Section IDs 1–8 are required. The Song section stores the two live lanes only; Sequencing stores Rings/Drums performance timing and Rings steps; Motion stores the two-live-part automation.
- `project_slot_store.h` validates exact native envelopes and uses caller-owned staging with the existing A/B flash object. The flash payload limit remains 3,840 bytes.
- The native codecs, bundle, zero-copy decode/view helpers, slot-store helpers, and source-slot extraction helpers have focused host tests.
- CI run [46566947938](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/46566947938) passed the focused native project codec step.

These tests establish the format and generic storage boundary. They do not establish that project UI, flash save/load, autosave, or boot restore use RICP.

## Live runtime bridge: current boundary

`ric_project_runtime_capture_live()` captures the live Rings/Drums sequence timing and quantization, Rings steps, two-part motion, and the two-lane Song arrangement. `ric_project_runtime_apply_live()` prevalidates the eight-section state and applies the module/performance state under the stopped-transport and IRQ-exclusion rules.

The live apply bridge intentionally rejects a non-empty Song arrangement today. It must not arm a chain whose source slots have not been loaded and validated. The source-slot helpers are separate, tested building blocks; they are not yet connected to `chain_prepare()` or playback publication.

The native source-slot path must continue to:
- load each distinct referenced project slot once;
- reject missing, erased, legacy FUN, truncated, CRC-invalid, unsupported, or malformed records;
- extract only Rings/Drums performance, timing, quantization, and applicable motion;
- preserve the currently loaded Rings/Drums sound patches, Clouds, Marbles, Drum kit, and Global mix;
- stage every referenced source before publishing any cache/config changes;
- leave the old cache/config unchanged and keep chain arming clear on every failure.

The RAM-only `chain.source[4]` playback cache is transient and must not be serialized.

## Production project persistence is still legacy FUN

The production-facing project workflows in `firmware/src/project.c` still use the legacy project model:
- `project_save_as()` captures the legacy project and writes `proj_pack()` output to `OBJ_PROJECT0 + slot`;
- `project_load()` reads and imports the legacy record;
- rename, erase, info, RAM cache and boot flash population still use the legacy `project_store_t` model;
- autosave hashes the legacy project state, writes FUN data, and restores through `proj_import()`.

The clean-break target remains unchanged: FUN1..FUNA records must be rejected as empty/invalid, never converted or retained as a hidden fallback. Do not remove the legacy path until native project-slot, autosave, boot, names/list metadata, rename and erase have been migrated together and tested.

## Authoritative state and production-link blockers

The ordinary firmware project-facing Rings/Clouds control-state module and the linked DSP ABI mailboxes are distinct boundaries. Host tests now link the ordinary control-state module, and the linked ABI mailbox/lifecycle tests pass. This does not prove that every authoritative FM-1 control is synchronized to the actual DSP runtime.

The production native live bridge remains conditional on `RIC_DSP_LINKED`. The normal production build does not yet link the pinned Rings/Clouds DSP objects. `FELUCCA_RIC=1` is a diagnostic link only; it uses linker overrides to retain an ELF/map for accounting and is not a releasable image.

The production audio path is not connected. Do not remove the DSP-link guard, enable `FELUCCA_RIC=1` for release, or connect Rings → Clouds as a side effect of persistence work.

## Current CI evidence — Dec 1, 2026

Latest confirmed run: [46566947938](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/46566947938), commit `deb8f02ff6eca59d67be5c001be3284401e5968a`.

Passed:
- pinned AC79 SDK assets install;
- target C/C++ ABI smoke probe;
- pinned Rings/Clouds DSP compile-only;
- linked Rings C ABI state mailbox;
- linked Rings/Clouds DSP lifecycle;
- Rings-to-Clouds rate/FIR/bounded pipeline;
- compact Rings delay-line prototype;
- FM-1 regression firmware build;
- focused native project codecs;
- ASan/UBSan UI diagnostic;
- compact-effects golden render export;
- engine-switch diagnostic;
- lean FM-1 memory build.

The full host regression suite still reports exactly two FM6 UI assertions:
1. edited FM6 patch round-trip through project and user preset;
2. FM6 editor-page / recording automation behavior.

These are still live legacy FM6 expectations. They must not be hidden or deleted as a test-only fix. Remove FM6 runtime, editor, preset, and persistence coherently only after the native persistence migration and its acceptance tests are complete.

The linked Rings/Clouds memory diagnostic still fails its resource gates:
- linked image: 581,932 bytes, over the application slot limit;
- `.data + .bss`: 58,400 / 73,728 bytes, 15,328 bytes free;
- POOL: 361,856 / 368,640 bytes, 6,784 bytes free, below the required 8,192-byte margin.

The linked pool includes Rings Part storage (61,296 B), Rings Strummer storage (524 B), Clouds processor storage (8,684 B), Clouds large recording buffer (75,776 B), and Clouds small recording buffer (65,344 B). Do not shrink or remove required model/mode buffers without proving the upstream allocation and all four Clouds modes remain correct. No target audio-block deadline has been measured; the 2.901333 ms half-frame deadline remains an unverified constraint.

The lean build passed, but it is not evidence that the linked Rings/Clouds diagnostic or production image passes.

## Required integration sequence

1. Make the production DSP/runtime footprint viable with measured code, RAM, POOL, stack and audio-block margin; keep all five Rings models and all four Clouds modes.
2. Prove authoritative synchronization for Rings, Clouds and Marbles controls in both capture and apply directions.
3. Connect native source-slot staging to chain preparation and publish the two-lane arrangement/cache atomically only after every referenced slot validates.
4. Migrate project save/load, rename, erase, empty-slot detection, names/list metadata, RAM cache and boot flash population to the native bundle as one coherent change.
5. Migrate autosave signature, write and boot restore to persistent native state only; reject all FUN records without conversion.
6. Remove the old FUN model, FM6 patch attachments, FM6 user-preset bank/editor/runtime and obsolete compatibility code only after native persistence works.
7. Run failure-injection tests for A/B flash writes, corrupt/short/legacy records, invalid sections, failed capture/apply, all four slots, chain source failure, rename/erase, autosave retry/wear policy, boot restore, and stopped/running transport.
8. Run default and alternate host suites, ordinary production target link, memory checks and measured audio timing diagnostics.

## Acceptance criteria

- Normal production firmware uses the native runtime bridge without diagnostic linker overrides.
- Rings, Marbles, Clouds, Drums, Global, Song, Sequencing and Motion round-trip against authoritative live state.
- All four project slots and autosave use only the RICP envelope; legacy FUN records are rejected and never imported.
- Song-chain source slots are validated before arming; failed preparation never mutates the published cache/config.
- A failed or interrupted A/B flash write preserves the previous valid record.
- Project list/name display, rename, erase, autosave and boot restore agree on the same native state.
- No live FUN or FM6 project-patch persistence references remain after the clean-break migration.
- Target code size, RAM, POOL, stack and audio timing have measured safe margin before release.

## Safety boundary

Until these criteria pass, keep the existing project persistence workflow intact, do not advertise native save/load as active firmware functionality, and do not connect the live Rings-to-Clouds audio route.
