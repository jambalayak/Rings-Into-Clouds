# Two-part runtime migration — source inventory

Status: source audit only. No runtime constants or DSP paths have been changed by this document.

Audit basis: branch `rings-remove-fm6`, commit `9a0ecc420b45a36248f12a66bfb43aa2bdeec471`.

## Target invariants

- Exactly two live audio parts: part 0 is the single Rings instrument; part 1 is the dedicated eight-lane Drums engine.
- Marbles remains a sequencer / modulation source associated with Rings, not an audio part.
- Clouds remains a bypassable processor associated with Rings, not an audio part.
- Keep all five Rings resonator models and all four Clouds modes.
- No SLOOP/Felucca FUN project migration, old four-track layout, FM6 patch persistence, DIGITAL conversion, or legacy engine-ID compatibility.
- Do not alter audio DSP connections in this migration.
- Do not create or publish installable firmware without separate approval.

## Confirmed four-part assumptions

| File | Current assumption | Required migration |
|---|---|---|
| `core.h` | `NPART=4`, `NTRK=NPART`; `NPART_LIVE=2` maps live Rings/Drums onto old project tracks 0 and 3; static assertion freezes FUN layout | Replace the bridge with native two-part runtime and independent native persistence dimensions. Remove legacy project mapping helpers after all callers are converted. |
| `engines.c` | Four-entry `TRK_DEF`; FM6 is engine 12; SLICE is optional engine 13; engine display list includes both | Set defaults for Rings + Drums only; remove FM6 and SLICE from registration and selection without disturbing Rings' own FM Voice model. |
| `seq.c` | MIDI grids, held-note tables, key tracking, stop/release, quantized recording and many loops sized/iterated by `NTRK` / `NPART`; a partial `project_live_part()` filter exists | Convert MIDI input, held notes, keyboard routing, arpeggiator and sequencing state to exactly two live parts. Keep song/transport timing correct. |
| `voice.c` | Voice budget and part loops use `NPART`; spread and bend state use `NTRK` | Make voice allocation, spread and bend state two-part, retaining the shared voice budget and Rings voice behaviour. |
| `mod.c` | Modulation work array sized by `NTRK`; second-core clear uses `C1_NP` | Resize and validate all modulation state against the two live parts; preserve Marbles modulation source/destination semantics. |
| `fx.c` | Insert and per-part cost arrays sized by `NTRK`; mixing and LFO loops iterate `NPART`; second-core masks use `NPART` | Restrict inserts, mix, LFO and core masks to Rings + Drums. Keep the existing audio graph and effect ordering unchanged. |
| `song_chain.c` | Song section stores timing and quantize for `NTRK`, while slot lanes are already `NPART_LIVE`; application loops still visit four tracks | Replace the mixed legacy/native layout with two-part song sections and test silent lanes, repetitions, stop/restore and slot transitions. |
| `ui.c`, `ui_input.c` | Many program-change, pattern, undo, confirmation and MIDI arrays use `NTRK`; some controls map through `NPART_LIVE`; DIGITAL-to-FM6 conversion remains in input path | Remove old track selection/mapping and conversion; make every visible track, program-change and input destination correspond to Rings or Drums only. |
| `editor.c` | Protocol sizes and replies advertise `NTRK`, three values per track, four-track song rows and engine/preset state | Define a new native two-part editor contract; no compatibility response fields for old four-track or FM6 patch editing. |
| `project.c` | FUN1..FUNA frozen structures, four-track arrays, FM6 packed patches, old drum migration and MIDI conversion | Replace as one coherent new native project implementation; do not trim fields from old serialized layouts. Add round-trip, malformed, checksum and unknown-version tests before switching load/save. |
| `main.c` | Power-on initialises all `NTRK` entries using four-entry `TRK_DEF` | Initialise only Rings and Drums with explicit native defaults. |
| `build.py`, `target_budget.py` | Generates FM6 patch header and includes FM6 render functions in target budget | Remove FM6 generator and budget entries only after source/build references are removed; update the measured budget from a successful new target build, not by guessing. |

## Safe implementation order

1. Freeze this audit against a passing CI baseline. A running or cancelled workflow is not a passing baseline.
2. Define native project structures and pure encode/decode validation tests independently of live state. Explicit magic, schema version, payload size and integrity check; reject malformed/unknown data before applying any state.
3. Implement native project save/load for Rings, Marbles, Clouds, Drums, tempo/transport/scale, sequencing, modulation assignments and project name. Round-trip every field; reset absent optional fields to documented defaults.
4. Migrate song-chain and editor protocol to two parts; add focused host tests for every exposed slot, silent lane, step recording, MIDI route and section transition.
5. Migrate runtime arrays and loops in sequencing, voice, modulation, FX, UI and boot. Change shared part-count constants only after all consumers are migrated and tests pass.
6. Remove FM6 engine, runtime, UI, editor, preset and flash-storage paths; remove DIGITAL-to-FM6 conversion and its generated assets.
7. Remove SLICE engine, storage, UI and optional build paths separately, without deleting unrelated sample or ADPCM functionality.
8. Search the entire repository for stale FM6/MSFA, SLICE, FUN1..FUNA and four-part bridge references. Distinguish the retained Rings FM Voice model from the separate FM6 engine.
9. Run full host regressions, target build, DSP compile checks, linker/memory diagnostics and native project tests. Keep this branch isolated.

## Guardrails

- The old four-part `NPART/NTRK` arrangement is currently shared by runtime and persistence; it cannot be changed safely in a one-line edit.
- The current live-to-project bridge does not constitute the approved final architecture.
- Keep Rings, Marbles, Clouds and Drums state; remove only unrelated legacy synth and compatibility systems.
- No audio DSP connection changes, installable firmware, release, or merge are authorised by this audit.
