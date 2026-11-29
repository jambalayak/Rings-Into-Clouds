# FM6 removal dependency map

Date: 2026-11-29

Status: read-only dependency audit. This document records why the current
engine-list trim is not a complete FM6 removal. No firmware source, audio
routing, or project behavior was changed for this audit.

## Revisions and evidence

- Audited source branch: `rings-clouds-recording-capacity-probe`
- Audited source commit: `e310c542d7f9db367cec75372250a53d11570c1d`
- Follow-up isolated branch created for the removal experiment:
  `rings-clouds-no-fm6-probe`
- Target evidence: GitHub Actions run
  `46247012572`, `-Oz no-unwind` artifact
- Target build report: `reports/firmware-link-Oz-no-unwind.log`
- Symbol evidence: `reports/rings-clouds.felucca.symbols.txt`

The engine-trim overlay replaces engine ID 12 with an inert descriptor and
removes it from the selectable engine order. That only hides FM6 from the
engine browser. It does not remove the FM6 implementation or its supporting
features.

## Remaining dependency map

| Area | Remaining FM6 dependency | Consequence |
| --- | --- | --- |
| Engine registry and defaults | `engines.c` still includes `eng_fm6.c` and `fm4_convert.c`. The original `TRK_DEF` also assigns FM6 to the second track. | The tombstone can still be the second track's default engine; the engine trim is not a complete default-state cleanup. |
| Synth DSP | `eng_fm6.c` includes `fm6_core.c` and generated `felucca_fm6.h`; it owns the FM6 patch, voice, LFO and cache state. | FM6 code and patch tables remain in the firmware link. |
| Project files | `project.c` defines FUN8 with four packed 128-byte FM6 patches. It also contains DIGITAL-to-FM6 conversion, FM6 patch initialization, validation, save and load paths. | Removing FM6 requires a new current project schema or a deliberate rewrite of project serialization. Existing FUN1..FUN8 compatibility is not required by the user's stated direction. The general project/sequence save feature should not be discarded accidentally. |
| User presets | `upreset.c` includes `up_fm6.c` and `fm6_vbank.c`; these store per-preset FM6 patches and migrate an older FM6 voice bank. | FM6-specific preset sidecars, bank storage, migration and load behavior remain. Generic user presets can remain for supported instruments after these paths are removed. |
| Editor protocol | `editor.c` includes `editor_fm6.c`; commands 68–71 transfer FM6 factory/track/user patches and commands 74–77 manage the FM6 voice bank. | The editor still exposes FM6-only protocol and flash operations. |
| UI and parameters | `params.c` retains FM6 names, patch-slot parameter handling, OPERATOR/OP ENV pages and graph IDs. `ui_graph.c` retains FM6 algorithm/operator diagrams and dispatch. `ui_fm6op.c` implements the operator editor. | FM6-only UI and parameter paths remain compiled. |
| Undo and legacy conversion | `ui.c` retains FM6 patch undo state and DIGITAL-to-FM6 conversion. `fm4_convert.c` implements that conversion. | Removing only the engine descriptor leaves compatibility code that can still create FM6 state. |
| Audio lifecycle | `voice.c` calls `fm6_eff_drop()` to invalidate the FM6 audio-side patch cache. | The voice path still references FM6 lifecycle code. |
| Build generation | `tools/gen_fm6_patches.py` generates the FM6 factory-patch header; the target build still reports eight FM6 patches generated. | The build continues to generate FM6 assets even when the engine is hidden. |
| Tests | FM6-specific tests include `fm6_test.c`, `fm6_eff_test.c`, and `fm6bank_test.c`; project, editor, UI and user-preset tests also contain FM6 assumptions. | Tests need to be split into removed-feature tests and retained generic project/preset/editor regression tests. |

## Binary evidence

The diagnostic `-Oz no-unwind` ELF still contains these named FM6 objects:

- Flash/read-only data: `FM6_FACTORY` 1,024 B, `FM6_INIT` 128 B,
  `FM6_ALG` 192 B, `FM6_CELL` 192 B, `N_FM6_PATCH` 168 B,
  `FM6_LEVELLUT` 20 B and `FM4_TO_FM6` 8 B.
- RAM: `fm6_patch` 624 B, `fm6_pgen` 16 B, `fm6_slot` 4 B and
  `fm6_own_ok` 1 B.
- POOL: `fm6_own` 512 B, `fm6_bank_read` 4 B and
  `fm6_bank_used` 4 B.
- The symbol table also retains FM6 patch, editor, bank and project helper
  functions; these listed data sizes are not the total FM6 code-size cost.

The target link succeeded at 554,280 B image size, 58,216 B RAM
(`.data + .bss`) and 356,336 B POOL. After the 2,048 B queue and 2,048 B
conversion reserves, only 8,208 B of POOL remained uncommitted. The link
report explicitly says that loader, `felucca.bin` and `.fwsc` generation
were skipped. These are compile/link diagnostics, not hardware tests.

## Safe removal order for the isolated experiment

1. Remove FM6 from the engine registry and startup defaults while preserving
   serialized numeric IDs until the new project format is defined.
2. Remove FM6 audio/DSP and DIGITAL conversion dependencies, then remove the
   FM6 cache hook from the voice lifecycle.
3. Remove FM6 operator UI, parameter pages, editor protocol commands, factory
   patch generation and voice-bank storage.
4. Replace FUN8/FM6-specific project serialization with a new clean format for
   the intended Rings/Marbles/Clouds project model. Keep generic sequencer,
   pattern, song and user-preset functionality that is still in scope.
5. Remove FM6-only tests and rewrite shared project, editor and preset tests
   around the new supported model.
6. Prove the result with target link checks that fail if FM6 symbols, strings,
   generated assets or a default FM6 engine reference remain; run all retained
   host tests and inspect memory reports.

No step above is authorization to merge, flash hardware, or generate an
installable firmware package. Rings-to-Clouds audio routing remains a separate
integration task and is not changed by FM6 removal.
