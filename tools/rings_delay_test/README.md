# Isolated Rings benchmark runner

This directory contains test-only code for the Harbor timing investigation.

## Runner contract

- `benchmark_runner.cc` owns a separate Rings `Part` in its own `.pool`
  storage. It does not call `ric_dsp_construct`, `ric_dsp_init`, or any
  production Rings/Clouds processing entry point.
- It executes the same fixed workload for all five approved Rings models and
  1-, 2-, and 4-voice settings: 8 warm-up blocks followed by 64 measured
  blocks per case. The incremental step API processes a bounded number of
  blocks per call so a diagnostic UI can stay responsive.
- A caller-supplied free-running tick function measures each case. Results
  include model, polyphony, elapsed ticks, an output checksum, and a finite
  output validity flag.
- Float and packed-24 variants are compiled as separate objects/builds. Do
  not link both runner objects into one image: each contains its own Rings
  implementation and reserved storage.
- No UI, USB/CDC, audio callback, production route, firmware package, or
  Harbor timing claim is included at this stage.

## Host execution tests\n\nThe host test compiles this same runner against the pinned upstream float Rings\nimplementation (with its normal, separately allocated upstream reverb buffer).\nIt checks argument validation, all 15 cases, result ordering, finite outputs,\nfinite checksums on repeated runs, and unsigned timer wrap handling. It is a functional\nrunner test only; host execution timings are not used as performance evidence.\n\n## Interpretation

A Harbor run can check that the incremental runner executes and compare emulator timings
between otherwise identical builds. Those timings are emulator-only and do
not establish PI32v2 hardware CPU performance. Actual FM-1 hardware timing
is still required before deciding whether packed-24 is suitable for the
production audio path.
