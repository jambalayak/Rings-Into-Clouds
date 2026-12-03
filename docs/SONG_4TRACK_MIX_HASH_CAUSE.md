# Song mix golden: the live sequencer boundary, not FM6 removal

## Finding

The original full-fixture sweep in runs #36 and #37 first changed the master render between:

- `94aeb771b77b2fc7fc3e393320d491609aa094da`: `1287ec2e20b5963c`
- `46ad3870ab5d97068d5df2c2c38bcd776d819b30`: `95f71e839ad0e738`

The cause is **`46ad3870` — “Run sequencer transport only on Rings and Drums”**. Its only changed file is `firmware/src/seq.c`. It changed the transport, recording and event-processing loops to iterate `NPART_LIVE` and map those live slots to project Tracks 1 and 4. The `NPART_LIVE` mapping constants were introduced earlier at `9471f3e7`; the runtime tick-loop change happens at `46ad3870`.

That commit changes which tracks receive sequencer events. It does not change the DSP, engine render functions, mixer or track effects. The original song fixture had events on legacy Tracks 2 and 3, so both stop contributing sequenced notes after the live mapping is applied. The original pre-FX diagnostic had removed Track 2 events in its child render, but still measured Track 3: Track 1 remained `47e953eaf7bcdc35`, Track 4 remained `8e55f96fcd7a305d`, and Track 3 changed from `9be9acf443cd1491` to `065976888ac29d25`.

The first transition predates the FM6 retirement work, which begins at `152f12c8). It is therefore incorrect to attribute the original master hash change to FM6 removal.

## Revised like-for-like proof

The revised sweep clears the step events of both Tracks 2 and 3 before the master render and the isolated pre-FX render at every candidate revision. It hashes only the accepted live parts.

Run #44 result:

- Every buildable four-tick and two-tick candidate produced master hash `95f71e839ad0e738`.
- Track 1 pre-FX was `47e953eaf7bcdc35` across every buildable candidate.
- Track 4 pre-FX was `8e55f96fcd7a305d` across every buildable candidate.
- Both renders in each candidate were deterministic.
- The same master hash appears in both tick-set cohorts; there is no within-cohort master change.
- The `7879c2b6` checkpoint did not build: `firmware/src/fx.c:399:51` references undeclared `FELUCCA_FM4`. The other candidates, including the firmware-source-equivalent HEAD snapshot `f5b39e74`, built.

This confirms that the accepted Tracks 1 and 4 render path is unchanged across the sweep. The live Rings + Drums master is `95f71e839ad0e738`; the old `1287ec2e20b5963c` golden represented the original fixture with the retired tracks' step events.

## Track 2 path audit

- Project storage and project loading still retain four track slots and their step data. The loader does not erase Track 2 or Track 3 steps; the live sequencer mapping prevents those tracks from being ticked.
- At the first-change commit, Track 2's power-on engine is FM6. At HEAD, `TRK_DEF[1]` is `ENGI_RESERVED_12` with preset 4. The retired ID is preserved on import; its parameters and engine-specific automation are normalized, not remapped to an audible engine.
- `trk_note_on()` rejects reserved engine IDs and `track_render()` returns silence before invoking an engine callback. The mixer still iterates four parts, and the shared voice pool still accounts for four parts; this is not a two-slot mixer or voice-pool conversion.
- Per-track insert/distortion tail handling remains in the four-part mix loop. The normalized retired Track 2 defaults disable those effects. Legacy send parameters are retained for compatibility but are not processed as sends.
- LFO sample-and-hold for parts 1–3 uses a shared RNG; part 4 uses its own generator. Track 2 can advance its LFO while it is still FM6 at the first-change revision, whereas the reserved-engine guard at HEAD returns before that work. The revised Track 1 and Track 4 hashes show no resulting change in the accepted renders.

## Golden update

The intended golden changes are limited to:

1. `song/4track_mix` → `95f71e839ad0e738`
2. Four missing TRIO voice-mode renders: POLY, MONO, LEGATO and UNISON.

No FM6 render entries remain in the current `tests/golden.txt`; the eight FM6 preset renders produced by the pre-removal checkpoint remain excluded. No other golden entries or CPU-budget baselines are changed.
