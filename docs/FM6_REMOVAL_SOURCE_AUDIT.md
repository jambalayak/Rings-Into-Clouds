# FM6 removal source audit

Audit base: `a2afc60c40c159a8b323e3072c0e122604c08895` on `rings-remove-fm6`.

This audit records dependencies to remove; it does not claim source removal is complete. The controlling requirements are in `docs/FM6_REMOVAL_INVENTORY.md`.

## Confirmed dependency areas

- `firmware/src/engines.c`: FM6 include/registration, selection order and former FM6 default track.
- `firmware/src/core.h`: engine IDs/counts and serialized parameter identifiers. Preserve numeric IDs; reserve ID 12 unavailable.
- `firmware/src/project.c`: FUN1..FUNA persistence, FUN8 fixed FM6 patch regions, DIGITAL-to-FM6 migration, project load/save and checksums. New policy: discard FM6 patch bytes on load/copy, zero fixed regions on save, make ID 12 tracks unavailable/silent, sanitize FM6 parameters/automation/locks, and preserve non-FM6 data and record geometry.
- `firmware/src/upreset.c`, `up_fm6.c`, `fm6_vbank.c`, `storage.c`: FM6 user-preset attachments, bank objects, migration and flash metadata; inspect backup/restore before removal.
- `firmware/src/voice.c`, `main.c`, `ui.c`, `ui_input.c`: runtime init, voice lifecycle, undo/signature state, preset and selection hooks.
- `firmware/src/editor.c`, `editor_fm6.c`, `params.c`, `ui_graph.c`, `ui_fm6op.c`: editor protocol, parameter pages, operator UI and charts.
- Web support includes editor protocol and emulator/editor/package code; audit every reference before deleting.
- FM6 DSP, conversion, generated data and tools must be removed only after retained callers are identified.
- MSFA licence/credits remain until a full retained-code scan proves no retained code uses that material.

## Exact baseline audit

The approved baseline counts were verified before removal: 8 FM6 factory-preset rows, 174 of 720 engine-switch rows containing ID 12 (546 retained), and exactly 3 approved FM6 target-budget rows. No other golden/budget changes are authorized.

## Execution limits

No Codespace is required. The available session can inspect and commit repository files through GitHub but cannot execute the C host suite in a local checkout. Do not invoke `./build.sh`, target firmware builds, packaging, GitHub Actions, installation or hardware. Report host tests as not run if no safe runner is available.