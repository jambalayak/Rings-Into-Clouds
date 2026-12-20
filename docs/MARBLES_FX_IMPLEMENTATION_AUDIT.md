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

## Upstream Marbles target-compile gate (2026-12-20)

- The pinned Mutable Instruments Eurorack revision `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4` is now included in the target compile-check workflow as a separate compile-only source set.
- The gate compiles in production mode (without `-DTEST`) using the existing portable stmlib target overlay. It covers `marbles/random/discrete_distribution_quantizer.cc`, `lag_processor.cc`, `output_channel.cc`, `quantizer.cc`, `t_generator.cc`, `x_y_generator.cc`, `marbles/ramp/ramp_extractor.cc`, and `marbles/resources.cc`.
- It deliberately excludes the STM32 application wrapper, hardware drivers, UI and settings-storage backend. The generated objects are written under `build/upstream-dsp-compile/marbles/` and are not added to either Rings/Clouds firmware link manifest.
- This is a target-compiler compatibility gate only. It does not yet establish a complete Marbles port, runtime instantiation, event scheduling, MIDI clock integration, persistence, Rings routing, CPU cost or memory fit. The eight translation units still need a real target compile run before they can be called target-compatible. The new working branch is not included in the existing FM-1 workflow's push-branch filter, and the available GitHub connection cannot dispatch Actions workflows, so no CI result is claimed.
- The upstream MIT notices remain in the pinned source files; no upstream source files are copied or modified by this change.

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


## Follow-up source audit (2026-11-29): clock domain and Clouds buffer contract

### Existing sequencer clock domain

- `events_block(n)` is the single shared transport boundary. In internal-clock mode, `seq_n` is the elapsed audio-sample count for the block. In external-clock mode, `seq_n` is the elapsed musical-grid count returned by `midi_clock_advance(fm1_ms)`; it is not a sample count.
- The external grid is `MIDI_CLOCK_GRID == 24000` units per quarter note, driven by the existing 24-PPQN MIDI clock. `midi_grid_advance()` converts that domain to samples with per-track fractional remainder, preserving timing across tempo changes and polymeter.
- The MIDI queue is drained inside `events_block`; accepted F8 clock messages are passed to `midi_clock_pulse(ms)`. This is the correct place to count newly accepted external pulses for a Marbles adapter. The adapter must not infer pulse counts from `seq_n`, nor treat external `seq_n` as samples.
- A Marbles integration should use the existing transport's `song.playing`, `transport_req`, `midi_clock.mode`, and clock-loss stop semantics. It should count accepted F8 pulses in the queue-drain loop (only from the selected clock source), and use audio samples only in internal-clock mode. One 16th-note event corresponds to six 24-PPQN pulses. RATE changes the internal base interval only; external mode remains phase-locked to incoming pulses. Reset phase on start/stop/restart and source changes. Do not create a competing transport or call note-on until the Rings destination is live.

### Pinned Clouds upstream buffer contract

- The pinned upstream is Mutable Instruments `pichenettes/eurorack` revision `f4cfa7697095a28d292bff758beb51deb49b5a86`, file `clouds/dsp/granular_processor.cc`.
- `GranularProcessor::Init()` stores the two supplied pointers and sizes, sets stereo mode (`num_channels_ = 2`) and normal fidelity (`low_fidelity_ = false`). It does not itself allocate the recording buffers or workspace.
- In stereo normal-fidelity `Prepare()`, upstream uses the small buffer size for each of the two channel recording buffers; it uses the unused tail of the large buffer (`large_size - small_size`) as DSP workspace. It then allocates diffuser, reverb, correlator and optional spectral workspace from that tail via `BufferAllocator`. The recording buffers are initialized as 16-bit buffers. Thus the current 86,144-byte large + 32,768-byte small layout means 32,768 bytes of recording memory per channel and 53,376 bytes of workspace, with both supplied buffers needing suitable alignment and lifetime.
- This verifies the intended buffer split and why the 32 KiB small buffer cannot simply be discarded or shrunk without changing Clouds recording duration or workspace capacity. It does not establish that moving the small buffer to `.pool` is currently link-safe: the diagnostic POOL has only 17,168 bytes free, so adding 32,768 bytes without first reclaiming at least 15,600 bytes would exceed the measured POOL region.

### Memory decision

- Keep the four `eng_mem` regions unchanged for now. `voice.c` calls `eng_mem_claim()` from engine switching and direct setup, while voice stealing, audio rendering/bookkeeping, sequencer and ARP processing still iterate over all four runtime parts. The current mapping helpers and two-part product intent do not, by themselves, prove that inactive legacy tracks cannot claim or render engine memory.
- A future two-region allocator must be designed against the actual live runtime indices (legacy project Track 1 and Track 4) and must safely silence/reject inactive Tracks 2/3 across project load, MIDI routing, selection, engine changes, voice stealing and audio rendering. Do not assume live part index 1 is legacy track index 1; the project-to-live mapping explicitly maps legacy Track 4 to live part 2.
- No source allocation, audio routing, buffer size, fidelity or serialized format was changed in this follow-up audit.


## Sequencer transport hook (2026-11-29)

- `seq.c:events_block()` now owns a Marbles runtime scheduler alongside the existing sequencer transport. It follows the actual `song.playing` state, resets on internal restart and incoming MIDI Start, stops on Stop / clock loss, and switches scheduler source when MENU > CLOCK changes.
- Internal mode advances the Marbles scheduler with the same audio-block sample count as the sequencer. Its base is the existing 1/16 interval (`div_samples(2)`); the Marbles RATE and JITTER controls determine each generated event's next interval.
- External mode counts only F8 pulses accepted from the selected USB/TRS clock source and schedules one Marbles event per six pulses (one 1/16 at 24 PPQN). It does not treat the external musical-grid `seq_n` as samples.
- The control-rate generator now runs against this shared timing and stages the latest note/gate/step event in private runtime fields. **It does not call `trk_note_on` / `trk_note_off` and therefore cannot yet sound Rings.** The existing Rings routing and gate-duration path must be added and tested separately.
- Current limitation: external mode is phase-locked at one event per six MIDI clocks; the Marbles RATE/JITTER interval values are not yet used to subdivide or vary external-clock event spacing. That behavior needs a tested pulse-domain rate/jitter design before claiming full Marbles clock parity.
- No project serialization, track mapping, Rings DSP, Clouds DSP, or drum routing was changed. The change has not yet been confirmed by a target build or hardware test; the docs-only follow-up commit does not trigger CI.


## Note-routing preflight (2026-11-29)

- The live-part mapping in `core.h` is explicit: `LIVE_PART_RINGS == 0`, `LIVE_PART_DRUMS == 1`; `live_project_track(LIVE_PART_RINGS)` maps to legacy project Track 1, while live Drums maps to legacy project Track 4. The runtime array remains `trk[NTRK]` with four legacy slots, so a future Marbles-to-Rings call must target `trk[LIVE_PART_RINGS]`, never infer the live index from the serialized track number.
- `voice.c` exposes translation-unit-local `trk_note_on(track_t *, note, velocity)` and `trk_note_off(track_t *, note)`; because `voice.c` is included before `seq.c` in the firmware unity translation unit, these helpers are visible to the sequencer implementation. Note-on respects mute and engine-switch fade queues, applies the track's modulation matrix, and follows its configured poly/mono voice mode. Note-off releases matching voices and handles mono fallback.
- This does **not** make it safe to route the current Marbles event into `trk[0]`: the current Rings C++ ABI is still a compile/link diagnostic rather than a verified live engine in the audio engine table. Until Rings is a real live destination, sending generated notes to `trk[0]` could trigger an unrelated legacy engine. Keep event staging separate and do not add note-on/off calls as a placeholder.
- Gate timing also remains unresolved for external clock. Internal `events_block(n)` uses audio samples, while external mode advances the sequencer in MIDI musical-grid units. A gate scheduler must either convert external grid deltas with the same per-track `midi_grid_advance()` remainder discipline or schedule gate edges directly in the accepted F8 pulse domain; it must not subtract external `seq_n` from a sample countdown. Tests should cover note-off on stop/clock loss, gate probability zero/one, restart, tempo changes, and rapid events before any live note routing is enabled.
