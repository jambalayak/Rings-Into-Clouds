# FM6 removal — dependency inventory

Status: audit only. This document does not claim FM6 has been removed.

## Scope

Remove the separate six-operator FM synthesizer and every FM6-only user-facing and persistence feature. Keep the Rings resonator's own FM Voice model: it is part of Rings and is not the FM6 engine. Keep the dedicated drum part. Marbles and Clouds remain modules associated with Rings.

No SLOOP/FUN project compatibility is required. The native RINGS INTO CLOUDS project format is to be designed independently. Do not change audio DSP connections in this removal pass.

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
3. Replace old project and preset persistence as a coherent clean break; old SLOOP/FUN saves are intentionally unsupported. **In progress:** native codecs and selected runtime adapters exist, but the old save/load and flash-slot seam is not yet replaced.
4. Remove FM6 from engine registry, boot, voice lifecycle and runtime polling.
5. Remove FM6 UI pages, graph code, editor protocol and patch/voice-bank storage.
6. Delete FM6/MSFA/conversion source and generated assets only after all references are gone.
7. Search the full tree for `FM6`, `fm6`, `MSFA`, `msfa`, and retired DIGITAL conversion references.
8. Run host tests and target build. Confirm Rings' five selected models, Marbles, all four Clouds modes and Drums remain represented.
9. Keep the branch isolated. Experimental Harbor test builds are authorized for user testing, but do not merge or publish a release and do not claim physical-hardware readiness without the remaining integration and validation gates.

## Known blocker

FM6 is coupled to historical FUN project and user-preset formats, and old architecture notes describe migration of legacy Track 4 drums. The clean-break decision supersedes that compatibility plan. Do not piecemeal-delete FM6 patch fields from old serialized layouts; replace persistence with the new native schema first.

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
