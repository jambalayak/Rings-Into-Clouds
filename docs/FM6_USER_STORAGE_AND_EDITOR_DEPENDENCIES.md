# FM6 user-preset, voice-bank, and editor dependency audit

Status: read-only source audit on `rings-clouds-no-fm6-probe`. No firmware behavior or storage was changed by this audit.

## Findings

### 1. The generic user-preset records are not FM6-only

`firmware/src/upreset.c` owns the 32 generic user-preset slots. Each record stores an engine ID, name, the common parameter vector, and a 16-step pattern. The same records are used for non-FM6 sounds and patterns, so deleting `upreset.c` would also remove useful generic user preset/pattern functionality.

FM6 is layered beside those records:

- `up_fm6.c` stores one packed 128-byte FM6 patch per user-preset slot in the separate `OBJ_UPFM6` object.
- The patch is tagged against the corresponding generic record, so a changed/reused record cannot accidentally inherit a stale patch.
- `up_store_cat()` writes the generic record first, then writes the FM6 patch only when `r.engine == ENGI_FM6`.
- `up_load()` calls `upf_track_load()` after loading generic parameters. That helper restores the FM6 patch, or falls back to the factory/init patch.
- `up_boot()` calls `upf_boot()`, which also contains a one-time migration from the retired legacy 27-slot FM6 bank (`OBJ_FM6BANK`) into FM6 user-preset sidecars.
- Generic phrase/pattern browsing and loading (`up_has_pat`, `up_pat_load`) are independent of FM6 and should be retained if the new Rings/Marbles/Clouds project model still needs user patterns.

**Removal implication:** remove the FM6 sidecar and its migration, but retain/rework the generic user-preset record layer only after defining the clean Rings/DRUM/SLICE preset model. The user has explicitly rejected preserving old FM6 saves, so do not carry forward `OBJ_UPFM6`, `OBJ_FM6BANK`, or their migration as compatibility features.

### 2. The 32-voice FM6 bank is an independent flash subsystem

`firmware/src/fm6_vbank.c` implements the FM6-only 32-voice bank:

- It exposes `fm6_bank_read` and `fm6_bank_used` to the FM6 engine/UI.
- It uses flash sector `0xE7000` (`ST_VBANK_*` / `OBJ_FM6VB`) and the two autosave sectors as a staging/commit mechanism.
- The editor protocol writes a whole bank through BEGIN, per-voice WRITE, and END with a CRC; boot completes an interrupted staged copy.
- The voice records are 112 bytes each in storage, reconstructed into packed 128-byte editor records.
- It is initialized by `fvb_boot()` from `up_boot()`.

This subsystem is not shared with Rings, Clouds, Marbles, DRUM, or SLICE. It can be removed as a unit only after removing every caller and symbol consumer (including FM6 UI/MIDI program-change browsing and editor protocol commands 74–77). The flash object ID/region must be checked against the storage map before any reuse; it must not simply be reassigned to another purpose.

### 3. Editor protocol dependencies

`editor.c` includes `editor_fm6.c` and dispatches every request through `ed_fm6_handle()`.

- Commands 68–71: FM6 patch GET/PUT/LIST/ERASE. These access track patches, factory patches, FM6 user-preset sidecars, and a retired bank target.
- Commands 74–77: FM6 voice-bank BEGIN/WRITE/END/LIST. These call the flash-bank implementation.
- The autosave hold condition in `editor.c` specifically protects the 74–76 bank transfer window.

Once FM6 is removed, the handler include and dispatch, command constants/branches, bank-transfer autosave hold, and editor protocol documentation/tests must all be removed together. Do not renumber or repurpose these command IDs as part of this work; leave them unimplemented/reserved.

### 4. Other cross-links that block a safe isolated deletion

- `ui.c` keeps FM6 patch state in undo snapshots and restores it for sound undo/redo.
- `ui.c` contains FM6 factory/voice-bank program-change selection and SLOT browsing.
- `voice.c` calls `fm6_eff_drop()` in the audio lifecycle.
- `engines.c` still registers the FM6 engine and FM4 conversion.
- `project.c` still serializes the old FUN8/FM6 patch representation and DIGITAL-to-FM6 conversion paths.
- `params.c`, `ui_graph.c`, and `ui_fm6op.c` contain FM6 parameter pages and operator UI.
- The editor protocol tests, user-preset tests, project tests, and backup tests have shared cases that currently assume FM6 support.

### 5. Safe removal sequence

1. Define the new clean Rings/Marbles/Clouds project and preset data model first, including which generic phrase/pattern features remain. The old FM6 save format is intentionally not migrated.
2. Remove FM6 from engine selection/defaults and remove DIGITAL-to-FM6 conversion, while preserving numeric engine IDs as reserved tombstones until the new schema no longer serializes the legacy registry.
3. Remove FM6 user-preset sidecars and migration (`up_fm6.c`) while retaining generic user preset/pattern support as required by the new model.
4. Remove FM6 voice-bank flash support (`fm6_vbank.c`), editor commands 68–71 and 74–77, UI/MIDI bank browsing, and the associated autosave transfer hold.
5. Remove FM6 undo state, audio lifecycle hooks, operator UI, generated factory patches, and DSP files.
6. Rewrite shared project/editor/preset/backup tests for Rings/Marbles/Clouds + DRUM/SLICE; remove FM6-only tests.
7. Run the FM6 acceptance gate against firmware source, generated assets, and the final target ELF symbol report, then run all retained host tests and all target compile/link configurations.

## Current conclusion

No FM6 source or storage has been removed in this commit. This audit confirms that the voice bank and patch sidecar are FM6-only, while the generic user-preset/pattern container is shared and must be preserved or deliberately redesigned. It also identifies the editor, UI/MIDI, audio lifecycle, and project serializer call sites that must be cleared before deleting FM6 DSP files.
