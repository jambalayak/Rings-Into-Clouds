# Chat 4 — UI design and implementation

**Status:** Newly established; implementation has not started.  
**Proposed feature branch:** `feature/rings-into-clouds-ui`  
**Ownership:** Complete user interface, from design through firmware implementation and UI-focused validation.

## Mission

Replace the legacy FM-1 user interface with a coherent, purpose-built Rings Into Clouds instrument interface. Own visual design, navigation, display rendering, physical-control/touch interaction, UI state and UI testing.

The Harbour screenshot supplied on 2026-12-25 shows the legacy FM-1 navigation and parameter-card layout. Existing Rings parameter cards and Marbles controls do not constitute the new instrument UI. Do not treat this as a simple reskin or add-on page: inspect the existing UI architecture and design a complete instrument experience.

## Product scope

Exactly two live tracks:
- **Track 1 — Rings only.**
- **Track 2 — Drums only.**

The instrument also includes:
- Rings: Modal, Sympathetic String, Inharmonic String, FM Voice and Quantized Sympathetic Strings.
- Clouds: Granular, Stretch, Looping Delay and Spectral, with a clear bypass.
- Marbles as a sequencer/modulation source, not a synthesizer.
- Standard sequencer option.
- Master reverb, which must remain available.
- Appropriate global and performance controls.

Do not reintroduce FM6, SLICER, SAMPLE, String-and-Reverb or unrelated legacy engines/features. Rings FM Voice is not FM6. Preserve all five Rings models and all four Clouds modes.

## Design direction

Create an original, coherent instrument UI with distinct but related visual identities for Rings, Clouds, Marbles and Drums. The approved direction is inspired by the visual character of the Mutable Instruments ecosystem—recognisable module identities, expressive but legible typography, deliberate colour, clear parameter groupings and tactile controls. Do not simply reproduce another product's panel artwork.

Design for the actual FM-1 display resolution and its physical controls. Prioritise legibility, clear hierarchy, quick access to performance-critical parameters, useful visual feedback and minimal navigation overhead. Show a proposed screen map and visual direction before committing to a large implementation.

## Required UI areas and behaviour

### Instrument/home
- Clearly show the two-track instrument and active track.
- Provide obvious access to Rings, Drums, Sequencer, Clouds/FX and global settings.
- Show playback/transport state and relevant active/bypass states.
- Avoid exposing retired engine choices or legacy FM-1 pages.

### Rings
- Select and identify all five supported models.
- Expose pitch, structure, brightness, damping and strum.
- Display useful current values and model-specific context.
- Ensure changes reach the real Rings audio state.

### Clouds
- Select Granular, Stretch, Looping Delay and Spectral.
- Provide a visible bypass control and mode indication.
- Expose essential mode-specific parameters.
- Preserve tails and correct bypass semantics.

### Marbles
- Present exactly the user-facing controls Rate, Jitter, Length and Steps, plus a clear enable/run state.
- Do not present X1/X2/X3/Y/T1/T2/T3 as ordinary user-facing controls.
- Explain or visually communicate its role as a sequencer/modulation source.

### Sequencer
- Support Marbles and the standard sequencer.
- Make the active sequencer, playback state and track assignment clear.
- Provide appropriate Play/Stop and pattern/step interaction.

### Drums
- Provide access to the dedicated drum track and its relevant controls.
- Keep drum controls and state separate from Rings.

### Effects and global
- Keep master reverb available and controllable.
- Provide appropriate global level and instrument settings.
- Make Clouds bypass and reverb state clear.

## Audio and shared-interface integration

Chat 4 owns UI presentation, navigation and input handling. Chat 3 owns the audio consumer and authoritative audio-facing parameter interface/mailbox implementation.

Before connecting controls, coordinate with Chat 3 on:
- Parameter identifiers, ranges, units, scaling and defaults.
- Snapshot/mailbox ownership and safe publication/consumption.
- Update cadence and thread/interrupt constraints.
- Bypass, tail and parameter transition semantics.

Do not create display-only controls, duplicate the audio parameter bridge, call DSP directly from UI drawing/input code, or perform expensive work in the audio interrupt. A control is not complete until it updates the intended audio state.

Coordinate with Chat 1 for Rings model/parameter semantics and Chat 2 for Marbles and standard-sequencer behaviour. Request agreement before changing shared contracts.

## Testing and definition of done

Use targeted host tests first. Test actual firmware UI paths, not only isolated drawing helpers:
- Navigation, page transitions and state restoration.
- Physical knobs, buttons and touch/keybed interaction as applicable.
- Display values and parameter changes.
- Rings model selection and all five models.
- Clouds mode selection, parameters and bypass.
- Marbles enable/run and Rate/Jitter/Length/Steps.
- Standard sequencer navigation and playback.
- Track 1/Track 2 restrictions.
- Reverb and global controls.
- UI-to-audio parameter publication and application.
- Redraw responsiveness while audio is running.

A successful UI test must prove both visible feedback and propagation to the intended parameter/audio state. Do not declare completion based on mockups or screenshots alone. Avoid unnecessary full CI runs and repeated Harbour packages; report exact tests and workflow links.

## GitHub workflow and boundaries

Repository: `jambalayak/Rings-Into-Clouds`  
Proposed dedicated branch: `feature/rings-into-clouds-ui`

Before work:
1. Read `coordination/CHAT_COORDINATION.md` and all four chat status files.
2. Check the latest coordination commit and feature-branch refs.
3. Inspect the existing UI drawing, input, page, display and parameter code.
4. Identify overlap with Chat 3's current UI/audio integration work before editing.
5. Publish a screen map/design proposal and shared-interface requests.

Keep implementation on Chat 4's dedicated feature branch. Do not modify Chat 1, Chat 2 or Chat 3 feature branches, overwrite their work, or merge their branches. Selectively coordinate shared contracts; Chat 3 retains ownership of audio-facing interfaces and runtime processing.

The coordination branch is documentation/contracts only, never a firmware integration branch. Chat 4 owns this file and should append concise dated progress entries with branch/HEAD, commits, changed files, tests, handoffs, blockers and next safe action.

Protect `main` and `rings-into-clouds-development`. No automatic commits or pushes without first showing what changed and why and receiving the user's explicit permission for necessary commits. No merge, release, firmware packaging, flash/install, diagnostic-baseline change or production live-audio activation without explicit approval. Report every commit, file change and test result.

## Initial handoffs

- **C4→C3-001 — OPEN, Chat 3 owner:** Confirm the authoritative UI-to-audio parameter interface and current mailbox ownership. Provide parameter names/ranges/units/defaults, publication/apply rules and thread-safety constraints for Rings, Clouds, reverb and global controls. Chat 4 must not duplicate or bypass this bridge.
- **C4→C1-001 — OPEN, Chat 1 owner:** Confirm the authoritative five-model Rings model identifiers and user-facing parameter semantics/ranges, including any model-specific presentation constraints.
- **C4→C2-001 — OPEN, Chat 2 owner:** Confirm Marbles Rate/Jitter/Length/Steps semantics and the standard-sequencer/transport state interface the UI should expose.
- **Chat 4 next action:** Inspect the current UI architecture and prepare a proposed screen map plus implementation boundary plan. Do not start broad UI rewrites until overlap with Chat 3 is reconciled.

## Update log

### 2026-12-25 — Chat 4 startup, branch and architecture audit
- **Feature branch created:** `feature/rings-into-clouds-ui`, based on the inspected integration branch at `202e59cbfebb670934b675bd9a01b8b6d9675701`. Chat 4 branch currently points to that same base commit; no firmware files have been changed.
- **Protected refs checked:** `main` = `662cf043e379159794ebeaafe9e0114d3594ce03`; `rings-into-clouds-development` = `ef68828915be1d67edf1e9c683fcea08916b4593`. Neither was modified.
- **Coordination refreshed:** Read the shared protocol and all four status files. Chat 1 final DSP HEAD is `f8c0e5e965971d6d932b10f7c32e447af3930042`; Chat 2 producer HEAD is `c9d4ef50cc92393f9f486a7108cf51753d682772`; Chat 3 integration branch now includes the silence-fast-path test follow-up at `202e59cbfebb670934b675bd9a01b8b6d9675701`. Chat 3's latest status reports pinned host tests and target compile/link checks passing for its preceding production commit, plus an integrated Harbour diagnostic package; actual Harbour UI/audio behaviour still requires user validation.
- **Architecture audit:** Confirmed 240×240 display; DMA-backed drawing with cached/lazy redraw; TIMER5 input scan with UI state/drawing handled in the main loop; physical controls include four parameter knobs, Select, Algorithm, Presets and Play/Stop; page-family descriptors are in `params.c`. Main-loop Rings control publication uses `ric_rings_publish_controls()`; Clouds parameters use `ric_clouds_set_params()`; reverb has its own setter. These are existing integration seams, not permission to bypass Chat 3's authoritative audio bridge.
- **Design/screen map:** Retain the agreed eight destinations—Performance, Rings, Clouds, Marbles, Sequencer, Drums, Effects and Global—with a persistent transport/track context. Use a dark, instrument-like surface and restrained identities (Rings amber, Clouds sea-green, Marbles violet, Drums copper). The Performance view is the landing surface; Rings and Drums are the only track instruments; Sequencer selects Marbles or Standard; Clouds and Reverb live under Effects but remain one-tap reachable. Keep Marbles' enabled state visible and show only Rate/Jitter/Length/Steps as its ordinary controls.
- **Initial implementation boundary:** Preserve low-level display driver and timer/input scanning where possible; replace product-facing navigation, screen drawing and input dispatch through a RIC-specific UI layer. Before selecting exact source files, inspect `felucca.c` include order and all top-level UI call sites because this firmware uses an include/combined-source arrangement. No broad rewrite started.
- **Cross-chat requests — OPEN:** C4→C3-001 requests exact mailbox/parameter contracts and thread-safe publication rules; C4→C1-001 requests model IDs and parameter semantics/ranges for all five Rings models; C4→C2-001 requests Marbles control semantics and standard-sequencer transport/state interfaces. Chat 4 will not wire audio controls until these are confirmed.
- **Tests:** None run. No UI firmware edits, builds, packages, Harbour tests, merges, releases or flashes. Only this coordination status file was updated in this entry; branch creation was the separate, explicitly approved setup action.
- **Next safe action:** Continue read-only inspection of UI dispatch/build inclusion and identify the smallest testable integration seam while awaiting the three interface replies.


### 2026-12-25 — Coordination file established
- Added Chat 4 ownership and this UI handoff to `coordination/three-chat-handoff`.
- No UI feature branch, firmware source change, build, test or Harbour package was created or run as part of this documentation update.
- Feature implementation awaits Chat 4 startup and the required cross-chat interface review.
