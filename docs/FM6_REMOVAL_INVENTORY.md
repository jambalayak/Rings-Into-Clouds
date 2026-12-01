# FM6 removal — dependency inventory

Status: audit only. This document does not claim FM6 has been removed.

## Scope

Remove the separate six-operator FM synthesizer and every FM6-only user-facing and persistence feature. Keep the Rings resonator's own FM Voice model: it is part of Rings and is not the FM6 engine. Keep the dedicated drum part. Marbles and Clouds remain modules associated with Rings.

Compatibility is retained while the 29 Nov handover conflict is unresolved. Preserve the existing FUN1..FUNA project reader/writer, non-FM6 track data, engine IDs, and serialized layouts. Do not replace the old project system or use the native project prototype as a shortcut. Do not change audio DSP connections or audio buffers in this removal pass.

**Approved FM6-save policy (2026-12-01):** a saved FM6 track remains at reserved engine ID 12 and is unavailable/silent at runtime. Preserve its serialized engine ID, parameters, and 128-byte legacy patch payload opaquely when loading and saving; do not interpret, render, edit, convert, or discard that payload. Engine ID 1 (retired DIGITAL) also remains reserved and unselectable; remove DIGITAL-to-FM6 conversion and preserve its non-FM6 serialized data without conversion. Neither reserved ID may appear in engine browsing or selection.

## Source dependency map

| Area | Current source | FM6 responsibilities to remove |
|---|---|---|
| Engine registry | `firmware/src/engines.c`, `core.h` | FM6 include/registration, index/name, engine validation and FM6 default track |
| DSP | `eng_fm6.c`, `fm6_core.c` | Six-operator synthesis and MSFA tables/state |
| Conversion | `fm4_convert.c`, `eng_digital.c` | Retired DIGITAL-to-FM6 sound conversion and conversion-only tables |
| Boot/runtime | `main.c`, `ui_input.c`, `voice.c` | FM6 init, polling, patch lifetime and engine-specific voice handling |
| Parameters/UI | `params.c`, `ui.c`, `ui_graph.c`, `ui_fm6op.c` | FM6 name, operator pages, algorithm diagrams, envelope displays and patch-slot controls |
| Editor protocol | `editor.c`, `editor_fm6.c` | FM6 patch and voice-bank commands and response fields |
| Presets | `upreset.c`, `up_fm6.c`, `fm6_vbank.c` | FM6 patch attachment, user patch bank, voice bank, legacy DIGITAL fallback |
| Project persistence | `project.c` | FUN1..FUN10 compatibility, FM6 patch blocks, DIGITAL migration and legacy track conversion |
| Flash storage | `storage.c` | FM6 bank object IDs, sector handling and obsolete FM6 commit records |
| Tests/tools | `tests/fm6_*.c`, `tests/fm4_*.c`, `tools/gen_fm6_patches.py` | Remove FM6-only tests/generators or replace with no-FM6 invariants |
| Licence | `LICENSES/Apache-2.0-msfa.txt` | Remove only when no remaining source uses MSFA; preserve licences for retained code |

## Important distinction

Rings' own FM Voice resonator model is not the six-operator FM6 synthesizer. Do not remove that Rings model while removing FM6.

## Removal sequence and gates

1. Establish current branch build/test baseline and record CI results.
2. Define the new native project schema and round-trip tests before deleting legacy project code. **Complete:** Rings, Marbles, Clouds, Drums and Global sections have field-wise codecs and a tested native bundle.
3. Keep the existing project and preset persistence system. Preserve non-FM6 data and all existing serialized layouts while removing FM6 runtime patch/bank storage. The four 128-byte FM6 project payloads remain only as opaque legacy bytes under the approved preservation policy; this is not live patch storage. Native codecs/adapters remain experimental and must not replace legacy persistence in this removal.
4. Remove FM6 from engine registry, boot, voice lifecycle and runtime polling.
5. Remove FM6 UI pages, graph code, editor protocol and patch/voice-bank storage.
6. Delete FM6/MSFA/conversion source and generated assets only after all references are gone.
7. Search the full tree for `FM6`, `fm6`, `MSFA`, `msfa`, and retired DIGITAL conversion references.
8. Run host tests and target build. Confirm Rings' five selected models, Marbles, all four Clouds modes and Drums remain represented.
9. Keep the branch isolated. No firmware build, Harbor package, installation, distribution, merge, or release is authorized by this task. Do not claim physical-hardware readiness without the remaining integration and validation gates.

## Compatibility boundary

FM6 is coupled to historical FUN project and user-preset formats. Remove FM6-only user-preset patch attachments, FM6 voice-bank objects, and FM6-only flash commit records, but retain the legacy project record sizes and patch-byte offsets. On import/export, preserve the four 128-byte FM6 patch regions as opaque bytes. An FM6 engine ID (12) must remain unchanged and unselectable; its track is silent rather than converted or silently rewritten. DIGITAL engine ID 1 is likewise reserved and is never converted to FM6. Keep the existing project save/load path and non-FM6 serialized fields intact.

The user approved removal of the eight `preset/FM6/*` entries in `tests/golden.txt`, all 174 `tests/union_golden.txt` rows whose engine-switch sequence contains ID 12 (retain the other 546 rows), and the three FM6-only target budget entries (`fm6_render`, `fm6_op_run`, `fm6_op_fb`). Do not edit `song/4track_mix` or any other golden/budget entry.

## Current branch state at audit

The FM6 source files and references listed above still exist. Previous commits changed documentation and enabled CI on this branch; they did not remove runtime FM6 code.


## Progress update — 2026-11-30

- The native project envelope, five-section bundle and Rings, Marbles, Clouds, Drums and Global codecs have focused host tests.
- Rings and Drums runtime adapters are present. Clouds now has an atomic C ABI project-state snapshot and codec adapter; its linked ABI round-trip and invalid-quality rejection tests pass.
- The pinned Rings/Clouds compile, linked C ABI test, linked lifecycle tests, native project codec tests, FM-1 firmware build and lean memory-diagnostic build passed in workflow `46354100705`.
- The host regression suite still reports exactly two FM6-only failures: FM6 patch round-trip through legacy project/user-preset storage, and FM6-only editor pages/recording automation. The selected-track UNDO fixture now passes. These tests should be retired or replaced as FM6 code is removed, not fixed by restoring FM6.
- FM6 runtime/UI/preset source is still present. No old project save/load path has been removed, no live Rings-to-Clouds audio route has been enabled, and no Harbor firmware artifact is claimed by this update.


## Latest verification — 2026-11-30

- Commit `ea8e267` adds the Global runtime adapter, with atomic capture/apply for the project name, active global settings, routing mode and both live-part MIDI channel assignments.
- Global section size is 22 bytes; the complete five-section bundle is 929 bytes of payload and 945 bytes including its envelope.
- Workflow `46356085946` passed the target ABI probe, pinned DSP compile, linked Rings/Clouds ABI and lifecycle tests, full FM-1 build, all focused native project codec/adapter tests, ASan/UBSan diagnostic, and lean memory-diagnostic build.
- The host UI regression suite reports exactly two failures: `FM6 ops: the edited patch round-trips through a project and a user preset` and `FM6 ops: the pages on FM6 only; a turn while recording writes no automation`. The editor UNDO-after-load test passes. These two tests are FM6-specific legacy coverage and will be removed/replaced with FM6 removal.
- No legacy project persistence replacement, live DSP route activation, or Harbor-ready firmware artifact is claimed.


## Whole-project runtime adapter verification — 2026-11-30

- Commit `2b43006` composes the Rings, Clouds, Drums and Global runtime adapters with the live Marbles control/generator state in `project_runtime_adapter.h`.
- The adapter captures into caller-owned scratch storage to avoid a large firmware stack frame, validates all five sections before applying, requires the dedicated DRUM engine target, and documents the stopped-transport/audio-IRQ exclusion and transient Marbles scheduler reset requirements.
- The linked host test proves full bundle capture, mutation, restore, recapture equivalence, invalid-bundle rejection, invalid-engine rejection and capture failure atomicity.
- Workflow `46357266627` passed the linked runtime adapter test, all native project codec tests, target ABI/DSP checks, FM-1 firmware build, ASan/UBSan diagnostic and lean memory-diagnostic build.
- The only failing step is the host UI regression suite, with exactly the two FM6-only legacy tests recorded above. The selected-track editor UNDO test passes.
- The adapter is not yet wired into `project.c` or flash storage. Legacy project persistence remains unchanged until the live Rings/Clouds control and audio integration boundaries are ready.


## Focused dependency audit — 2026-11-30

The following references were rechecked against the current source tree after the two host UI failures were reproduced. This is a removal map, not a claim that any of these paths have been removed.

### Engine and runtime ownership

- `engines.c`: FM6 is registered at engine index 12, appears in `ENGINE_ORDER`, and is the fallback for the reserved DIGITAL index 1. The part-memory union is sized partly for FM6 state.
- `core.h`: `ENGI_FM6`, FM6 patch-slot parameter descriptors and the old DIGITAL compile switch remain. The live Rings/Drums project-track mapping is separate from this legacy four-track storage.
- `main.c`: calls `fm6_init()` during startup.
- `voice.c`: drops the audio-owned effective patch when leaving FM6 and has FM6-specific voice-envelope lifecycle handling.
- `ui.c`: owns FM6 patch state in the undo snapshot, includes FM6 bytes in the track signature, performs DIGITAL-to-FM6 conversion, applies FM6 presets and initializes FM6 patches.
- `ui_input.c`: contains the retired DIGITAL preset path and the editor/preset interactions that can select FM6.

### UI and editor protocol

- `params.c`: names engine index 12, keeps the FM6 SLOT enum and defines OPERATOR / OP ENV / OPERATOR 2 pages.
- `ui_graph.c`: includes `ui_fm6op.c`, renders the 32 FM6 algorithm charts and patch envelope, and incorporates FM6 patch generation into redraw signatures.
- `ui_fm6op.c`: implements operator selection, byte editing, patch ownership and undo.
- `editor.c`: includes `editor_fm6.c`, advertises FM6 patch and voice-bank protocol capabilities, dispatches commands 68..71 and 74..77, and retains DIGITAL conversion on preset requests.
- `editor_fm6.c`: exposes per-track, factory and user-preset patches plus the voice-bank write protocol. Removing the C file alone would leave command dispatch and advertised capabilities inconsistent.

### User presets, flash and project persistence

- `upreset.c`: includes FM6 patch and voice-bank stores, migrates the retired FM6 bank, attaches FM6 patch data to user presets, and treats DIGITAL records as FM6 on load/list.
- `up_fm6.c`: stores a separate packed patch beside each FM6 user preset and includes legacy bank migration.
- `fm6_vbank.c`: implements the separate 32-voice bank.
- `storage.c`: reserves object IDs and flash sectors for the old FM6 patch and voice banks.
- `project.c`: still writes/reads FUN1..FUNA, stores four packed FM6 patches, converts DIGITAL tracks and restores legacy four-track state. This remains the largest persistence blocker: the new native bundle and runtime adapters are not yet wired into the save/load, autosave or boot path.

### Regression coverage and exact remaining FM6 UI failures

- `tests/ui_test.c::test_fm6_ops()` contains both currently failing checks:
  - edited FM6 patch round-trip through project and user-preset storage (`SLOT OWN`);
  - FM6-only editor pages and no automation written while recording.
- The same test file also contains FM6 algorithm-chart, patch-footer, undo, preset-order and retired-DIGITAL conversion coverage. Those tests must be replaced with Rings/Drums and no-FM6 invariants as the corresponding implementation is removed; do not simply skip the FM6 test function.
- `tests/run_tests.sh` still builds FM6 engine, effective-patch, voice-bank and DIGITAL-conversion test binaries. The default host UI build and the optional `FELUCCA_FM4=1` build have different scopes and both must be reviewed.
- The project and user-preset tests still explicitly assert legacy DIGITAL-to-FM6 and FUN-format conversion. They must be rewritten for the native clean-break persistence contract before the old conversion code is deleted.

### Safe implementation order

1. Finish and verify the active recording-fixture CI run; it is independent of FM6 removal.
2. Replace the legacy project/user-preset persistence seam with the tested native bundle, including boot restore and flash-slot rejection of old FUN payloads. Keep the existing flash driver only where its low-level storage primitive remains useful.
3. Remove FM6 and DIGITAL from the engine registry, runtime init/poll/voice lifecycle, parameter metadata and editor selection as one compile-tested change.
4. Remove FM6 editor pages, charts, undo/signature state and editor-protocol commands/capability advertisements.
5. Remove FM6 user-preset attachments, voice-bank storage and obsolete flash object handling.
6. Replace FM6/DIGITAL tests with explicit no-FM6 invariants and native Rings/Drums round-trip tests; then delete the now-unreferenced DSP, conversion and generated assets.
7. Run the complete default and alternate-configuration host suites, target firmware build, memory diagnostics and final source-tree reference scan.

No FM6 implementation or assertion is deleted by this audit-only update. The two known UI failures remain intentionally visible until the corresponding features and legacy persistence paths are actually removed.

## Latest CI confirmation — 2026-11-30

Workflow `46430737219` (commit `bc378e5951254b6005c13d89b3ca4e6e69a9d7c1`) confirms the migration-aligned timer5 phase assertion passes: Rings and Drums retain matching sequencer phase under saturated learned-CC load. The long-run external-clock suite and the full MIDI control/clock integration suite also pass. The host UI regression now reports exactly the two known FM6-only failures listed above; no other host UI assertion failed in that run. The ASan/UBSan UI rerun passed, and target memory diagnostics passed their configured limits (RAM free 15,424 B; POOL free 9,456 B in the retained-DSP diagnostic image). This does not establish production audio timing or authorize live DSP routing.
