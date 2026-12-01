# FM6 removal source audit

Audit base: `rings-remove-fm6` at `920103475845b509ca108c03edade284a811bc72`.
This is a source-dependency inventory, not a removal commit. No firmware, audio-buffer,
or live DSP code was changed by this audit.

## Findings confirmed from source

### Engine registry and defaults
- `firmware/src/engines.c` includes `eng_fm6.c`, `fm4_convert.c`, and optionally
  `eng_digital.c`; registers FM6 at engine ID 12 and DIGITAL at ID 1 under
  `FELUCCA_FM4`; its engine-order and selection helpers include FM6; track 2 defaults
  to FM6 PAD.
- `firmware/src/core.h` defines engine count, DIGITAL's reserved ID, and the FM4
  compatibility compile flag. FM4 parameter IDs 61..80 are part of the serialized
  parameter numbering and must not be renumbered as part of engine removal.
- Removing the FM6 engine therefore requires preserving the numeric engine slots and
  ensuring IDs 1 and 12 cannot be selected, while selecting a non-FM6 safe default.

### FM6 runtime, voice and UI
- `firmware/src/eng_fm6.c` owns FM6 patch state, per-track patch generations,
  effective-patch cache, LFO, note state, factory slot handling and render callbacks.
- `firmware/src/voice.c` has an FM6-specific effective-cache invalidation hook and
  comments on FM6-owned envelopes. These references must be removed or made generic
  without changing audio buffer flow or unrelated DSP.
- `firmware/src/editor.c` includes `editor_fm6.c`, exposes FM6 editor commands,
  reports FM6 factory/bank capabilities and converts DIGITAL preset/editor requests.
- `firmware/src/ui_graph.c` includes `ui_fm6op.c`, contains FM6 algorithm/operator
  charts and graph render paths, plus optional DIGITAL charts.
- `firmware/src/params.c` contains FM6 and DIGITAL engine labels, FM6 parameter
  descriptors/pages, and operator-envelope UI definitions.
- `firmware/src/upreset.c` includes FM6 patch and voice-bank storage, boot/migration
  hooks, FM6 fallback selection, and DIGITAL-to-FM6 conversion on load.

### Project persistence compatibility
- `firmware/src/project.c` stores four 128-byte FM6 payload regions in the FUN8
  layout, initializes them from FM6 factory data, validates packed patch bytes,
  converts DIGITAL project tracks to FM6, and applies FM6 patches during project load.
- The approved compatibility policy is to keep the existing project reader/writer and
  serialized layout, retain engine IDs 1 and 12 as reserved, and preserve the four
  legacy 128-byte payload regions opaquely. They must not be interpreted, rendered,
  edited, converted or discarded. The FM6-specific live patch application must be
  separated from opaque project-byte round-tripping.
- DIGITAL-to-FM6 conversion is not compatible with that policy and must be removed.
  Saved DIGITAL records/layouts must remain unchanged rather than being converted.

### Tests and baselines
- FM6-only tests: `tests/fm6_test.c`, `tests/fm6_eff_test.c`,
  `tests/fm6bank_test.c`.
- DIGITAL/FM4 conversion-only tests: `tests/digital_test.c`,
  `tests/fm4_test.c`, `tests/fm4_div0_test.c`.
- Mixed tests requiring selective edits: `tests/ui_test.c`,
  `tests/project_test.c`, `tests/upreset_test.c`, `tests/union_test.c`,
  and `tests/run_tests.sh`. Non-FM6 project, UI, preset and engine-switch
  assertions must remain.
- Approved baseline removals only: eight FM6 rows from `tests/golden.txt`;
  174 rows containing engine ID 12 from `tests/union_golden.txt`; and the three
  FM6-only rows `fm6_render 364`, `fm6_op_run 72`, `fm6_op_fb 26` from
  `tests/target_budget.txt`. Preserve all other rows, including mixed-engine
  coverage, and leave `song/4track_mix` unchanged.

## Required removal sequence

1. Add/verify reserved engine descriptors and non-selectable ID checks while keeping
   all existing engine numeric IDs stable.
2. Separate project serialization from live FM6 patch state so legacy FM6 bytes
   round-trip opaquely; preserve non-FM6 project fields and DIGITAL bytes.
3. Remove FM6 engine registration, render/state/cache hooks, editor/UI/parameter
   support, preset/bank/generator code and FM6-only build references.
4. Remove DIGITAL DSP and FM4 conversion only after confirming no retained caller or
   shared parameter semantics depend on them.
5. Scan all retained sources and generated data before removing the MSFA licence and
   credits.
6. Selectively update mixed tests, add checks that IDs 1 and 12 cannot be selected,
   all other engine IDs are unchanged, and Rings FM Voice remains available.
7. Apply only the approved golden/budget removals, then run focused host tests.
   Firmware builds, Actions workflows, hardware tests, audio-buffer changes and
   production DSP routing remain out of scope.

## Execution limitation

The repository can be inspected and edited through GitHub's API, but this session has
no working local Git/network checkout to execute the C host test suite. GitHub Actions
are explicitly prohibited as a substitute. Consequently, this audit does not claim
tests pass and does not authorize unverified multi-file source changes. A source ZIP
or another local checkout would allow the focused host tests to be run without
invoking `./build.sh` or triggering Actions.
