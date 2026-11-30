# Native Project Runtime State Audit

Status: source-level ownership map; no production persistence or audio routing changed.

This audit follows the native project bridge from the live firmware call sites. It distinguishes state that is already owned by the running firmware from state that is still only held in the dormant Rings/Clouds ABI mailboxes.

## Marbles: live owner identified

- `firmware/src/seq.c` owns the live `marbles_engine_t marbles_engine`, transport, pending event, due queue and runtime flags.
- The same translation unit initializes the Marbles UI/control model, transport and generator in `marbles_runtime_init()`. Initialization is lazy and idempotent.
- The project bridge in `project.c` passes `marbles_ui` and `marbles_engine` to the native bundle adapter. The codec stores the eight control values, bank/enabled state, RNG, sequence index, memory count and 32 note/gate entries.
- `ui_input.c` edits the same `marbles_ui` model through `marbles_control_set()` and `marbles_control_select_bank()`; the control model is not a separate persistence-only copy.
- `marbles_project_prepare_load()` only calls the idempotent runtime initializer. It does not clear generator memory or the transport queue when already initialized. The capture call therefore ensures the globals exist before encoding them.
- The load path separately calls `marbles_project_resume_after_load()`, which resets transient transport/event scheduling and sets `marbles_project_resume_pending`. On the first subsequent PLAY, the scheduler preserves the restored RNG/sequence memory instead of reseeding it. This distinction must remain: transient scheduler state is reset on load, not on capture.

Remaining Marbles checks before production persistence:
- Confirm every control-page edit and every runtime mutation is excluded by the same IRQ boundary used for capture/apply.
- Test save before first PLAY, save during stopped-but-initialized state, and save after generated sequences; verify exact RNG and sequence memory round-trip.
- Test that capture never changes the due queue, pending event, generator RNG, step, or memory.

## Rings: mailbox is not yet the live owner

- `rings_clouds_abi.cc` owns a static seven-word Rings parameter mailbox and a cached applied patch.
- `ric_rings_get_project_state()` reads only that mailbox. `ric_rings_set_project_state()` writes it; `ric_rings_apply_pending()` copies values into the reserved `rings::Part` when the Rings process entry point runs.
- The ABI currently documents that the DSP objects are not constructed, initialized or processed by the normal audio path. The normal UI/encoder path has not been shown to publish model, polyphony, bypass, structure, brightness, damping and position to this mailbox.
- The native project adapter can therefore round-trip a mailbox fixture, but this is not evidence that it captures the sound currently selected or edited on the FM-1.

Required before Rings persistence is enabled:
1. Identify the authoritative Rings UI/parameter state and its edit/load hooks.
2. Make those hooks update the same project state used by DSP, with one validated mapping for all five approved models.
3. Prove edits are reflected by capture and load changes the running Rings instrument, not just the mailbox.
4. Keep transient voice/strummer history out of the project unless separately specified.

## Clouds: mailbox is not yet the live owner

- `rings_clouds_abi.cc` owns the Clouds parameter/mode/bypass mailbox and the cached applied snapshot.
- The C ABI provides coherent set/get operations, and `ric_clouds_prepare()` applies pending controls and calls upstream `Prepare()` outside the audio interrupt.
- `ric_clouds_process()` is a bounded process call only; it does not prepare or allocate. That separation must not be weakened.
- The ABI comment explicitly states that no audio route is attached. The normal UI/encoder path has not been shown to publish its live values to the mailbox.

Required before Clouds persistence is enabled:
1. Connect the actual Clouds controls to the same state snapshot read by project capture.
2. Apply a loaded snapshot in the main-loop preparation boundary, with audio excluded, before the next process block.
3. Prove all four modes, bypass, freeze and continuous parameters survive a real runtime save/load.
4. Preserve the fixed internal stereo Rings source and full-quality profile; do not add external-input controls.

## Production bridge and flash remain gated

- `project.c` compiles the native live bridge only under `RIC_DSP_LINKED`; the ordinary build compiles explicit failure stubs.
- `FELUCCA_RIC=1` remains a diagnostic link configuration, not a production firmware configuration.
- Project slots, rename/list metadata, autosave and boot restore still use the FUN project representation and its four-track/FM6 fields.
- The native codec and A/B slot helper tests do not change those live paths.

## Safe next sequence

1. Complete the Rings and Clouds UI-to-runtime ownership map.
2. Add host tests for state synchronization at the actual edit/load boundary, not only mailbox codec round-trips.
3. Resolve production DSP RAM/POOL, code-size, stack and audio-deadline margins without diagnostic linker overrides.
4. Only then make the whole-project bridge production-capable and migrate slots/autosave/boot as one transaction.
5. Keep the legacy persistence path intact until the above acceptance tests pass.

No live audio route, flash format, project UI or legacy compatibility path was changed by this audit.
