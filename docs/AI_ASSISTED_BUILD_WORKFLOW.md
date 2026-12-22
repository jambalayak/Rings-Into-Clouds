# AI-assisted build workflow

This document records the user's standing authorization and preferred workflow for AI-assisted development of Rings Into Clouds FM-1 firmware.

## Commit authorization

The user has explicitly authorized the assistant to make commits when the assistant judges a change necessary and appropriate for the build. This is ongoing permission for focused development work; the assistant does not need to ask for commit permission again for each suitable change.

The assistant should:
- inspect the current branch, relevant implementation, and working changes before editing;
- make focused, reviewable changes on a dedicated feature/development branch;
- commit changes when they are coherent and appropriately tested, rather than leaving completed work uncommitted;
- run targeted tests and diagnostics that cover the change, avoiding unnecessary full CI runs and long waits;
- report each commit SHA, the files changed, the reason for the change, and actual test/workflow results;
- preserve work from other sessions and avoid overwriting or reverting unrelated changes;
- be clear when a change is only an audit, scaffold, or preparatory boundary and not working live firmware.

## Boundaries that remain in force

This commit authorization does **not** authorize the assistant to:
- commit directly to protected `main` or `rings-into-clouds-development` branches;
- merge feature branches or pull requests;
- create releases, publish firmware, flash/install firmware, or claim hardware validation;
- change production memory budgets, diagnostic baselines, or acceptance thresholds without separate approval;
- enable incomplete or unverified live audio paths;
- modify files owned by parallel workstreams when those files are explicitly excluded from the task.

The assistant must continue using dedicated feature branches, preserve branch isolation, and obtain separate approval for any action outside these boundaries.

## Project product scope

The intended FM-1 build remains narrowly scoped to:
- Track 1: Rings, driven by Marbles or the standard sequencer;
- Track 2: drums;
- Clouds after Rings, optional/bypassable, retaining Granular, Stretch, Looping Delay, and Spectral modes;
- reverb.

Retain the five Rings models: Modal, Sympathetic String, Inharmonic String, FM Voice, and Quantized Sympathetic Strings. Rings FM Voice is not the retired FM6 engine. Remove unrelated legacy sound engines and features from the final product scope.

## Communication and test preferences

The user uses “Go” to mean continue with the next useful development action. Do not repeatedly ask for confirmation to proceed or ask the user to declare a terminal batch complete.

Prefer direct repository inspection and GitHub-based work over asking the user to copy terminal output. Keep updates concise and concrete. The user primarily works from Android and cannot rely on desktop Work mode or screenshots.

Do not claim tests, commits, workflow runs, builds, or hardware results unless the relevant tool or workflow confirms them. Avoid running the full firmware packaging workflow or producing a flashable image unless the user explicitly asks for it.
