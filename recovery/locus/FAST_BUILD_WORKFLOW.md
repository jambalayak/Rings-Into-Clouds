# RESONANT SKY — verified checkpoint build lane

## One-time clean baseline

Stage 13U replays the complete verified Stage 13T workflow on an isolated branch. Only after its previous CI gates and standalone package succeed does it export a content-addressed source snapshot, verified loader, all 64 PCM hashes, previous verification reports and an exact compiler fingerprint. No native or host objects or installer files are included in the source snapshot. The independent fast-replay job restores every hashed file in a fresh directory, reruns the browser and storage tests, compares 64 PCM hashes, links the native application and requires the exact baseline application and standalone package SHA-256. A compiler cache is keyed to the exact toolchain fingerprint; a miss downloads the original toolchain and checks its full content fingerprint. No cache entry substitutes for final code compilation.

Do not use a checkpoint for a candidate until the independent fast-replay job passes. Pin the successful run ID, artifact name, manifest SHA-256 and pipeline commit. Never select the newest artifact automatically. If the checkpoint expires or the compiler differs, stop and regenerate a clean checkpoint. Retain the original full clean suite for major releases and DSP work.

## Fast UI/navigation changes

Use the fast UI lane for a narrowly scoped change to app.c only. It rejects other source changes, changes to immutable factory records or names, and audio regressions. Author a trusted candidate overlay with patch(app_text), HOST (the actual host C assertion command), COMMAND and PASS_TAG. A fresh test run compares all 64 PCM hashes against the verified checkpoint, runs the continuous-browser regression plus the new feature test, tests two sustained grooves, runs storage tests, links the native image, checks RAM/pool and verifies loader and package integrity. The package report explicitly identifies fresh and inherited checks. Use the full workflow for DSP/preset/content/storage changes until separate fast lanes are validated.

For a new feature branch, copy fast-ui-workflow-template.yml into .github/workflows/ under an explicit feature-branch name. Replace the placeholders with the verified checkpoint run, pipeline commit, manifest digest, true compiler digest, candidate module path and unique stage file name. The template is not an active workflow and cannot execute without concrete pins.

## Performance

Measure the actual fast-replay job after the Stage 13U run succeeds; do not promise a duration before measurement. Reuse the checkpoint across UI changes, while retaining the clean independent release gate. A missed compiler cache may add download time. The baseline job itself intentionally still takes the full historical suite once. No reduction in DSP sample resolution, features, or memory safety limits.