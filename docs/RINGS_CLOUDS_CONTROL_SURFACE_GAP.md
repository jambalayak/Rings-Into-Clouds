# Rings and Clouds Control-Surface Integration Gap

Status: verified source audit on `rings-remove-fm6`. This is an implementation inventory, not a claim that the native DSP is running.

## Findings

### The normal FM-1 UI has no Rings or Clouds parameter editor yet

- `firmware/src/ui_input.c::edit_param()` has a dedicated `GR_MARBLES` branch. It initializes and edits the shared `marbles_ui` control model with `marbles_control_set()`.
- The OCT buttons also have a Marbles-specific bank selector in the same file.
- The same input handler has no corresponding Rings or Clouds graph branches, parameter setters, mode selectors or bypass handlers.
- `firmware/src/ui_layer.c` presents the two live parts as RINGS and DRUMS and provides their level/mute/solo affordances. This is not a Rings model/parameter editor or a Clouds processor editor.
- Therefore Rings/Clouds integration is not merely missing a mailbox synchronization callback: the user-facing edit surface and authoritative control models are not implemented in the normal UI path.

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

## Required implementation sequence

1. Define explicit Rings and Clouds control-state structs as the single source of truth for UI, project codecs and DSP parameter submission.
2. Add the Rings model selector and parameter editing for the five retained models; map the controls to the pinned Rings API with range validation.
3. Add Clouds mode, bypass, freeze and retained parameter editing; keep the internal stereo Rings source and full-quality recording profile.
4. Make UI edits update the shared state model. Capture must read it without mutation; load must validate and stage it before committing.
5. Add host tests that exercise the same state setter used by UI and verify the DSP submission snapshot, plus invalid-state atomicity.
6. Only after production construction, memory and measured audio timing pass, add the Rings/Clouds calls to the real audio pipeline. Clouds Prepare remains a main-loop/pre-audio operation; never move it into the ISR.
7. Migrate native project slots, autosave and boot restore only after the live DSP and persistence acceptance tests pass.

No source code, DSP routing, project format, flash path or firmware release was changed by this audit.
