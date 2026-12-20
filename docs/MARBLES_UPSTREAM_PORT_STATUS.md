# Marbles upstream port status

## Pinned source and compile gate

- Upstream: `pichenettes/eurorack`
- Revision: `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- License: MIT (retain upstream notices with copied/modified source).
- Target: FM-1 pi32v2 production compiler flags.
- Latest focused compile run: [50569222216](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/50569222216) — passed.
- Result: eight pinned Marbles algorithm/resource translation units compiled; objects were not linked into firmware.

The build-only compatibility overlay replaces the single `std::upper_bound` call in Marbles' `distributions.h` with an equivalent bounded binary search. This is required because the FM-1 target compile uses `-nostdinc++`. The pinned submodule is not edited.

## What the upstream algorithms actually require

The upstream T generator is not a per-step random-note function. `marbles::TGenerator` is a sample-stream processor with:

- a shared `RandomStream` and sample-rate initialization;
- master and external clock ramps plus two slave ramps;
- external-clock gate flags and reset handling;
- selectable T models/ranges, rate, bias, jitter, Deja Vu, sequence length and pulse-width controls;
- two gate outputs generated over a caller-supplied sample span.

The upstream XY generator is likewise a sample-stream processor. It produces three X channels and one Y channel from clock ramps, group settings, random sequences and output-channel quantizers. It has clock-source selection and explicit reset handling.

This means the current FM-1 event-per-step engine is not a compatible wrapper for either upstream generator. Replacing its implementation by renaming or directly substituting `marbles_engine_next()` would discard essential ramp, pulse, model and continuous-output behaviour.

## Current FM-1 integration boundary

The existing `seq.c` path owns transport timing and uses the local `marbles_engine_next()` generator to prepare a note/gate event. The event fields are staged in `seq.c`; the current Rings audio integration does not consume them. The routing and trigger-bridge headers are planning/calculation boundaries, not an attached Rings DSP route.

The upstream compile gate does not yet prove:

- construction or initialization of upstream generator objects in firmware;
- correct conversion from FM-1 clock/transport timing into upstream ramp and gate buffers;
- correct T1/T2 pulse scheduling and T3 master-clock semantics;
- X1/X2/X3/Y continuous modulation output and mapping to Rings controls;
- event-aware Strummer consumption at sample offsets;
- independent per-project save/load of all required generator state;
- RAM, pool and worst-case audio-block CPU fit.

## Adapter implementation contract

The detailed interface, timing/reset requirements, output mapping and host-test acceptance gates are recorded in [MARBLES_UPSTREAM_ADAPTER_CONTRACT.md](MARBLES_UPSTREAM_ADAPTER_CONTRACT.md). That contract is intentionally separate from the compile-gate status: it is a testable implementation specification, not a claim that runtime integration is complete.

## Safe integration sequence

1. Keep the current firmware audio path unchanged while building a portable adapter around upstream `TGenerator` and `XYGenerator`.
2. Define an FM-1-owned, fixed-size sample-block clock/ramp interface, including reset, start/stop, external-clock loss and sample-offset handling.
3. Add host-side deterministic tests for clock ramps, pulse offsets, reset, clock-source changes and continuous X/Y output before connecting Rings.
4. Map the two upstream T gate channels to T1/T2. Treat T3 as FM-1 master-clock/transport semantics rather than pretending it is a third upstream T output.
5. Feed X1/X2/X3 and Y into the existing Marbles routing model with explicit ranges, polarity and destination limits.
6. Extend the Rings Strummer boundary to consume bounded, ordered sample-offset events; retain the existing renderer as the no-event compatibility path.
7. Add per-project persistence and target cost measurements only after functional host tests pass.
8. Link and activate the adapter behind an explicit integration gate; do not alter diagnostic baselines to make it pass.

No upstream Marbles DSP is currently linked into or called by the firmware audio path. This document records the verified boundary, not a claim of completed integration.
