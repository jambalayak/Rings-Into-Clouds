# FM6 removal — current decisions and progress

Status: removal in progress; FM6 implementation is not yet removed. This document reflects the user's controlling instructions dated 1 December 2026 and supersedes earlier compatibility notes.

## Final design to preserve

- Track 1: Rings with all five resonator models, including Rings' own FM Voice model. This is not the FM6 engine.
- Marbles remains available to sequence and modulate Rings.
- Clouds remains optional and bypassable, with all four modes.
- Track 2: dedicated Drums. Drums stay.
- Do not remove any other synth engines in this task.

## Approved scope: remove FM6 only

Remove the separate FM6 six-operator engine, runtime, UI, editor protocol and web support; FM6 patch and user-preset support; FM6 voice-bank storage; FM6 generators and generated data; FM6-only tests; and FM4/DIGITAL-to-FM6 conversion.

Remove FM6 project patch data rather than preserving it opaquely. Do not load, retain, convert or copy old FM6 patch bytes. For legacy project formats with fixed FM6 patch regions, preserve required record sizes and offsets but write zeroes to those regions on save. An old FM6 track must load as unavailable and silent, retaining reserved engine ID 12. Handle old FM6 parameters, automation and locks so they cannot become active sound or be carried forward as FM6 state. Keep all non-FM6 project data loading correctly and update affected checksums without weakening validation.

Keep engine IDs stable. ID 12 remains reserved and unavailable. Do not invent a replacement sound: a former FM6 default track must be inactive/silent. No fallback engine may be substituted.

Remove the MSFA material, licence and credits only after a complete retained-source scan proves no retained code uses it. DIGITAL/ID 1 must not be converted to FM6. Do not remove other engines.

## Project compatibility and data safety

- Keep the existing FUN1..FUNA project system. Do not replace it with the native project prototype.
- Inspect migration, copy, backup and restore paths. Old FM6 patch bytes must not be copied or restored into new saved state.
- Preserve non-FM6 fields, record sizes, offsets and checksum validation.
- Do not add device-flash erase code or touch a device.
- Do not change audio buffers, audio quality, Rings delay storage or Clouds recording length.
- Keep live DSP routing and production chain playback gated.
- Leave `song/4track_mix` unchanged and report whether FM6 removal affects it.

## Exact approved reference removals

Verified against the branch before editing:

- `tests/golden.txt`: exactly 8 `preset/FM6/*` rows.
- `tests/union_golden.txt`: exactly 720 rows total; exactly 174 rows whose first-field engine-switch sequence contains ID 12; retain the other 546 rows byte-for-byte.
- `tests/target_budget.txt`: exactly these 3 entries: `fm6_render 364`, `fm6_op_run 72`, `fm6_op_fb 26`.

Only those approved entries are removed. Do not regenerate or alter other golden/budget entries.

## Current verified progress

- Starting branch HEAD was confirmed as `a2afc60c40c159a8b323e3072c0e122604c08895`.
- The approved baseline removals above have been applied in the current removal commit.
- Source audit confirms FM6 is still coupled to engine registration/defaults, project persistence, user presets/voice bank, editor/UI, voice lifecycle, web support and tests. These source removals remain outstanding; no source-removal completion is claimed.
- The project source currently documents FUN8's four 128-byte FM6 patch regions and DIGITAL-to-FM6 migration. Those paths must be changed to the zero-on-save, discard-on-load/copy policy above while preserving all non-FM6 project data and format geometry.
- MSFA licence removal remains gated on a complete retained-code scan.
- `song/4track_mix` was not edited. Its repository path was not resolved by the GitHub file endpoint during this pass, so impact is not yet verified.

## Test and execution constraints

- Focused host tests may be run only if they do not create firmware, firmware packages or target artifacts and do not invoke `./build.sh`.
- If host tests cannot be run in the available environment, finish safe source changes and report them as not run. Do not claim untested code works.
- Do not use GitHub Actions as a test substitute. Do not start workflows.
- No target firmware build, packaging, installation, Harbor testing, hardware access, distribution or release.
- Every pushed commit must include `[skip ci]`.
- Work only on `rings-remove-fm6`. Never modify `main`, `rings-into-clouds-development` or any other branch.

## Remaining source work

1. Remove FM6 registration, DSP/runtime, defaults, selection, voice lifecycle, UI, editor protocol and web support without changing other engine IDs.
2. Make former FM6 defaults inactive/silent.
3. Remove FM6 preset attachment, user-preset handling, voice-bank and flash object support; inspect backup/restore and migration for stale FM6 bytes.
4. Update legacy project import/save: discard FM6 patch payloads on load, zero fixed regions on save, silence ID 12 tracks, sanitize FM6 parameters/automation/locks, preserve non-FM6 records and checksums.
5. Remove FM4/DIGITAL-to-FM6 conversion after checking shared dependencies.
6. Selectively update mixed tests; add invariants for reserved ID 12, unchanged other engine IDs and retained Rings FM Voice.
7. Scan retained sources and generated data before removing MSFA licence/credits; report remaining FM6 references with reasons.
8. Run focused host tests if safely available; otherwise report not run. Do not fix unrelated failures.

## Final reporting checklist

Report final commit hash, files changed, host tests passed/failed/not run, remaining FM6 references with reasons, and whether any workflow started.