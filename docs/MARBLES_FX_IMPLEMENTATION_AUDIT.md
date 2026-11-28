# Marbles sequencer — implementation audit

Status: sequencer page, control model, lightweight original event generator and isolated transport scheduler are implemented. The host regression suite and target firmware build pass on the development branch. The official Mutable Instruments Marbles DSP is not ported, and the generator/scheduler are not connected to the live sequencer clock, Rings note/strum routing or audio DSP.

## Implemented

- `firmware/src/params.c`: dedicated `GR_MARBLES` page in the Sequencer family, after AUTOMATION. Its control state is currently static runtime UI state; it is not persisted.
- `firmware/src/ui_input.c`: K1–K4 edit the selected bank; OCT− selects CLOCK and OCT+ selects RANDOM.
- `firmware/src/ui_graph.c`: dedicated compact CLOCK/RANDOM renderer. STEPS is shown as a step count.
- `firmware/src/ui_help.c`: Marbles page help hint.
- `firmware/src/marbles_control.h`: eight-control model, two banks and helper functions.
- `firmware/src/marbles_engine.h`: deterministic, lightweight, control-rate event generator with bounded jitter, sequence memory/Deja Vu, pitch shaping and gate probability.
- `firmware/src/marbles_transport.h`: host-testable RUN/STOP scheduler with internal sample timing, tempo-change phase scaling, and external MIDI-clock priority (six 24-PPQN pulses per 1/16 event). It reports event counts only; it does not trigger audio or notes.
- `tests/marbles_engine_test.c` and `tests/run_tests.sh`: host tests for the standalone generator. These do not establish firmware audio integration or target performance.

## Verified memory-allocation findings (2026-11-29)

- `firmware/src/engines.c` defines `ENG_MEM_PART` as 12,888 bytes in the normal build (13,344 with ADPCM), then allocates `eng_mem[NPART]` in `.pool`. With the current frozen `NPART == 4`, the normal engine-state reservation is 51,552 bytes.
- `eng_mem_claim()` derives the part index from `t - trk`, accepts every index below `NPART`, and zeroes the selected engine's declared `engine_t.mem` bytes when ownership changes. It is called from `voice.c` on engine switches and direct engine setup.
- The current runtime still has four `track_t` objects. Voice allocation and audio bookkeeping also iterate over all `NPART` tracks. Therefore, reducing `eng_mem[]` to two entries or changing `NPART` is not safe merely because the product design has two live parts; the inactive-track runtime and project-load migration must first be proven unable to render or claim engine memory.
- The diagnostic C++ ABI currently places `ric_clouds_large_buffer[86144]` in `.pool`, but `ric_clouds_small_buffer[32768]` remains in `.bss`. Moving the small buffer to `.pool` could address ordinary-RAM pressure only if pool capacity, linker placement, alignment and the actual Clouds initialization contract are all verified together.
- No allocator or buffer-placement changes were made as part of this audit. The 51,552-byte reservation is a measured opportunity, not yet safely reclaimable memory.

## Not implemented

- Official Mutable Instruments Marbles DSP port and upstream revision audit.
- Firmware wiring from the tested transport adapter into the existing sequencer/MIDI clock queue, and gate/pulse duration routing.
- Marbles-to-Rings pitch/strum/CV modulation routing.
- Actual Rings DSP implementation in the live audio path; current generator output must not be routed into an unrelated legacy engine as a substitute.
- RUN/enable interaction and explicit start/stop behaviour.
- Versioned persistence for Marbles controls and modulation assignments.
- Marbles generator/transport integration tests on the target; the current target build only confirms compilation of the existing firmware, not live event routing.

## Architecture constraints

- The target live instrument has two parts: Rings (live part 1) and Drums (live part 2). The frozen FUN1..FUN10 project/protocol layout remains four tracks; legacy project Track 4 maps to live Drums part 2. Do not change `NPART`, `NTRK`, serialized layouts or checksum logic without completing the migration audit.
- Marbles is a sequencer/modulation source for Rings, not an audio track or third voice engine.
- Clouds is an optional/bypassable processor on Rings, not a separate track.
- Keep the five Rings models, eight-string capacity and natural decay. Do not reduce sound quality to work around memory failures.
- Do not consume FUN10 reserved bytes casually. Its 3840-byte size and checksum are frozen.
- External clock must take priority when selected; RATE only controls internal clock. JITTER must remain bounded within the current step.
- t controls Marbles gate probability; it must never randomly mute the Rings audio signal itself.
- T1 and T2 must preserve independent trigger edges, including overlaps; a level-OR implementation is insufficient.
- X1/X2 pitch offsets are summed with explicit bounded scaling. X3/Y modulation destinations, amount and polarity require defined mappings and persistence.
- Keep all audio work bounded and allocation-free in the interrupt. Verify CPU2 enabled and unavailable.

## Next implementation sequence

1. Stabilise the current branch CI and confirm the UI regression tests and host generator tests pass. Latest run `46193599721` passed the host regression suite, firmware build, compact-effects golden export, and 720 engine-switch sequences in both multi-core and one-core host paths.
2. Wire the tested transport adapter to the existing sequencer clock queue, preserving the existing transport's RUN/STOP and external-clock semantics. Do not emit audio notes yet.
3. Expand tests for step count, repeatability, Deja Vu memory, pitch range, gate probability extremes, clock changes, pulse overlap and disabled silence.
4. Complete the pinned upstream Rings source integration, then validate Rings alone against the FM-1 linker, RAM, POOL and CPU budgets. The combined Rings+Clouds diagnostic currently fails: XIP overflow 15,188 bytes; `.data+.bss` 90,868 / 73,728 bytes (17,140 over); POOL 351,472 / 368,640 bytes (17,168 free). The lean base build passes at 508,164-byte image, 61,220-byte RAM use and 145,720-byte POOL use. The diagnostic profile must be reduced with measured state/buffer savings, not reduced Rings fidelity.
5. Only after Rings DSP is in the live path, connect Marbles events to its note/strummer and modulation inputs. Preserve keyboard, MIDI and ordinary sequencer note sources.
6. Add versioned persistence outside the frozen FUN10 layout and migration tests.
7. Validate host regression, target linker, CPU, Harbor/emulator and physical FM-1 separately. Never report emulator or host tests as hardware validation.

## Current honest status

The Marbles UI, standalone generator and isolated host-testable transport scheduler are partial implementation. The latest host suite passes, including the scheduler tests, but the scheduler is not yet wired to the firmware sequencer clock or a working Marbles-to-Rings instrument. The normal target firmware build passes; the combined Rings+Clouds memory diagnostic does not. Rings/Clouds live audio integration and physical-hardware validation remain incomplete.
