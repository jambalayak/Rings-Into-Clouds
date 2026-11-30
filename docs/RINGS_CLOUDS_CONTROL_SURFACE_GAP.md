# Rings and Clouds Control-Surface Integration Gap

Status: verified source audit plus initial Rings UI-control adapter groundwork on `rings-remove-fm6`. This is not a claim that the normal UI or native DSP is running.

## Findings

### The normal FM-1 UI has no Rings or Clouds parameter editor yet

- `firmware/src/ui_input.c::edit_param()` has a dedicated `GR_MARBLES` branch. It initializes and edits the shared `marbles_ui` control model with `marbles_control_set()`.
- The OCT buttons also have a Marbles-specific bank selector in the same file.
- The same input handler has no corresponding Rings or Clouds graph branches, parameter setters, mode selectors or bypass handlers.
- `firmware/src/ui_layer.c` presents the two live parts as RINGS and DRUMS and provides their level/mute/solo affordances. This is not a Rings model/parameter editor or a Clouds processor editor.
- Therefore Rings/Clouds integration is not merely missing a mailbox synchronization callback: the user-facing edit surface and authoritative control models are not implemented in the normal UI path.

### Initial Rings control adapter groundwork

- Added `firmware/src/rings_ui_control.h`, a bounded front-panel adapter over the existing Rings project/ABI mailbox. It exposes structure, brightness, damping and position as 0..127 controls, all five Rings models, polyphony 1..4 and bypass.
- The adapter stages a complete project-facing snapshot, changes one field, then validates/applies the whole state. It does not keep a duplicate state copy, construct DSP, or process audio.
- Added `tests/rings_ui_control_test.c` and registered it in `tests/run_tests.sh`. It covers mapping, preservation of untouched fields and invalid-value rejection. The test passed in workflow `46472823360` (`Rings FM-1 UI control mapping and validation`). The workflow initially failed because the host test script was invoked directly without its executable bit; the workflow now invokes it as `bash tests/run_tests.sh`.
- The adapter is not yet called by `ui_input.c`, and no Rings graph/page has been added. Clouds still has no corresponding front-panel adapter.

### Clouds front-panel adapter groundwork

- Added `firmware/src/clouds_ui_control.h` as a bounded UI/main-loop adapter over the coherent Clouds project snapshot. It covers POSITION, SIZE, PITCH, DENSITY, TEXTURE, BLEND, SPREAD, FEEDBACK, REVERB, FREEZE, all four modes and BYPASS.
- Continuous controls other than PITCH map to 0..1. PITCH maps explicitly to -48..+48 semitones, matching the pinned upstream processor's `SemitonesToRatio(parameters_.pitch)` use. FREEZE and BYPASS are binary; MODE is four-position. IN GAIN is intentionally absent because its internal Rings-feed stage has not been implemented.
- Added `tests/clouds_ui_control_test.c` for mappings, mode selection, freeze/bypass, preservation of unrelated parameters and null/invalid control handling. Registered it alongside the Rings control adapter test in `tests/run_tests.sh`.
- These adapters operate on coherent project-facing state and do not write upstream processor memory directly. Neither adapter is yet wired into a screen page or encoder handler. No DSP routing is enabled.

### The ordinary audio path does not invoke the Rings/Clouds lifecycle

- `firmware/src/audio.c::audio_block()` calls `mix_block()` and then the existing USB/scope/click/output stages.
- The inspected `firmware/src/main.c` boot path initializes the existing Felucca parts and audio hardware. It does not call `ric_dsp_construct()` or `ric_dsp_init()`.
- The pinned DSP C++ translation unit exposes explicit construct/init/process functions, but those are not called from the normal app audio path.
- The current native DSP objects and workspaces are therefore reserved/linked in the diagnostic configuration, not a live Rings-to-Clouds signal chain.

### Consequence for project persistence

- A Rings mailbox snapshot cannot yet represent what a user has edited on the instrument because the normal UI has no Rings editor/state owner.
- A Clouds mailbox snapshot cannot yet represent what a user has edited on the processor because the normal UI has no Clouds editor/state owner.
- Applying a project to those mailboxes does not prove the sound engine or processor changes.
- Do not enable production native capture/apply, remove FUN persistence, or provide a Harbor test build on the basis of mailbox-only tests.

### Latest regression and memory status (workflow 46472823360)

- Target FM-1 firmware build passed.
- Native project codec tests passed, including Rings, Clouds, Marbles, Drums, whole-project adapter and flash-slot validation.
- Linked Rings/Clouds compile, lifecycle, five-model processing, four-mode Clouds processing, exact-rate scheduler, FIR and bounded pipeline checks passed in their dedicated host/diagnostic stages.
- The full host regression completed with exactly two failures, both retained legacy FM6 UI assertions: the FM6 project/user-preset round-trip and FM6-only pages/recording automation. All other reported UI assertions passed. These failures are not being hidden or deleted.
- Diagnostic linked image: 579,948 B; RAM 58,304 B / 73,728 B (15,424 B free); POOL 359,184 B / 368,640 B (9,456 B free). Lean image: 460,376 B; RAM 56,180 B / 73,728 B (17,548 B free); POOL 145,720 B / 368,640 B (222,920 B free).
- These are build/test diagnostics, not measured audio deadline performance or proof of a production Rings/Clouds audio route.

## Required implementation sequence

1. Finish the Rings page/encoder integration by calling the new adapter from the normal UI path, and render its values using the existing page graph conventions.
2. Add an equivalent Clouds UI adapter with explicit ranges/units derived from the pinned upstream parameter API, then add mode, bypass and freeze controls without reintroducing external-input options.
3. Add host tests that exercise the same setters called by the UI and verify project capture/load sees those exact values, including invalid-state atomicity.
4. Keep UI control state single-sourced through the existing ABI/project-facing snapshots; do not add a second independently mutable copy.
5. Only after production construction, memory and measured audio timing pass, add the Rings/Clouds calls to the real audio pipeline. Clouds Prepare remains a main-loop/pre-audio operation; never move it into the ISR.
6. Migrate native project slots, autosave and boot restore only after the live DSP and persistence acceptance tests pass.

No source code, DSP routing, project format, flash path or firmware release was changed by this status update.
