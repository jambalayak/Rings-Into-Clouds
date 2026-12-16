# Rings engine adapter and voice ownership

## Status

This is a source-verified integration design for the current Felucca-derived engine architecture. It is not an implementation: no Rings source, wrapper, or target build has been added.

## Findings from the current source

### Track and voice model

- `core.h` defines four parts/tracks (`NPART == 4`).
- Each `track_t` contains its own `voice_t v[NVOICE]` array, with `NVOICE == 8`.
- The allocator in `voice.c` enforces a **shared eight-sounding-voice budget across all four parts**. The per-track arrays are capacity, not four independent eight-voice allowances.
- `voice_start()` calls the selected engine's `note_on(track_t *, voice_t *)`; the render path calls its `render(track_t *, voice_t *, int32_t *, uint32_t, const vmod_t *)`.
- The engine receives the owning track and voice, so the adapter can identify the Rings instance from the track index without a global “current Rings” pointer.
- Engine voice caps are expressed through `engine_t.poly`; `trk_nvoice()` honours a non-zero cap below eight.
- Voice allocation can steal or release voices belonging to other tracks. The Rings adapter must therefore treat the track/voice pair as the ownership key and must not assume that a voice index is globally unique.

### Existing large-state memory is an overlay

`engines.c` currently allocates one `ENG_MEM_PART` region per part (12,888 bytes in the default build). The active engine claims that region. When a different engine claims it, `eng_mem_claim()` clears the new engine's declared memory size and changes the owner marker.

This is deliberately efficient for current engines, but it is not a persistent state store. A Rings resonator has long-lived internal energy and must not be placed in this overlay if changing away from Rings is expected to preserve its tail and instance state. Two Rings instances also cannot share one mutable `Part` object.

### Engine switch lifecycle

`engine_block()` runs at block boundaries. It fades the old engine, clears track voices, changes the effective engine, claims its memory and then replays queued notes. This gives the Rings adapter a safe point for instance activation/configuration, but it is still part of the audio-side block lifecycle: expensive object construction, buffer clearing, sample-rate preparation or FFT work must not be added there.

## Exact engine callback contract (pinned Felucca-Engines)

The repository's `firmware/engines` submodule is pinned to Felucca-Engines commit `1fa016b9702a76e2767b2bd9f108333f7c46e592`. Its `src/felucca_engine.h` defines the callback contract:

- `note_on(struct track *, voice_t *)` is called whenever a host voice starts or is retriggered.
- `render(struct track *, voice_t *, int32_t *out, uint32_t n, const vmod_t *)` adds samples to the output; it must not overwrite existing mix content.
- `block(struct track *)` is an optional once-per-block, per-track hook before voices.
- `post(struct track *, int32_t *out, uint32_t n)` is an optional once-per-block, per-track processor after voices; it can continue rendering a tail with no active notes.
- `engine_t.poly` caps the number of voices for that engine; zero means the full host voice count.
- `engine_t.mem` is a byte count in the one active engine-memory overlay for that track, not a persistent multi-engine allocation.

The header explicitly documents that voice-local `ph[]` and `s[]` are initialized/reset by the host and that selected state slots are restored after retrigger according to `engine_t.keep`. A Rings adapter must honour that contract or deliberately keep its own state outside the host voice slots.

This means a direct mapping of Rings' C++ `Part` to the Felucca `render` callback is not yet proven. Rings is a resonator processor with its own excitation/strummer and internal state; Felucca invokes a render callback per allocated note voice. The adapter must decide how the per-track Rings processor receives note events and excitation, then how its mono/stereo/block output is mixed without duplicating the same resonator for every host voice. Do not implement a naïve one-C++-`Part`-per-Felucca-voice wrapper.

## Required ownership model

1. Assign each part a stable Rings runtime slot, indexed by `track_t - trk`.
2. Give each slot its own independent Rings `Part`, `Strummer`, mutable parameters, excitation state, model configuration, and any wrapper-owned scratch/state buffers.
3. Never use a shared mutable Rings singleton. Static immutable tables/resources may be shared only where upstream code is read-only.
4. The selected product configuration has exactly one Rings slot. It is a per-track runtime assigned to the chosen Rings track; no second Rings Part or delay bank is reserved.
5. Keep Rings state in a dedicated, explicitly budgeted allocation rather than the current engine-memory overlay. If the instrument later chooses suspend/reconstruct-on-engine-switch, that must be a deliberate, tested policy and must define tail handling; it is not the default.
6. Keep each track's parameter and preset data in its existing track-owned state. The adapter translates those values into that track's Rings instance only.
7. Preserve the global voice allocator. The Rings port must not silently claim eight additional voices per instance or bypass stealing/release rules.

## Proposed C-facing adapter

Keep upstream C++ classes private to a C++ translation unit. The C firmware should see only an opaque slot identifier or an integer part index, scaled integer parameters, event flags, and audio-buffer pointers. Do not expose C++ class layout in a C header.

Conceptual API (names are proposals, not existing symbols):

- `rings_runtime_prepare(part_index, sample_rate)`: construct/prepare the selected slot outside the audio interrupt.
- `rings_runtime_reset(part_index)`: reset only that instance.
- `rings_runtime_set_params(part_index, params)`: update only that instance's configuration.
- `rings_runtime_note_on(part_index, voice_index, note, velocity, flags)`: excite the matching instance/voice.
- `rings_runtime_note_off(part_index, voice_index, note)`: release the matching instance/voice according to the adapter's verified Rings event semantics.
- `rings_runtime_render(part_index, voice_index, output, frames, modulation)`: bounded render for one voice/block, with no allocation or blocking.
- `rings_runtime_strum(part_index, strength, position)`: explicit strummer event where required by the chosen excitation design.

The actual API must be derived from the pinned upstream Rings interfaces and the base engine callback contract. In particular, verify whether one Rings `Part` naturally represents one polyphonic resonator engine and how its internal voice allocation relates to Felucca's per-track `voice_t` allocator. Do not assume a one-to-one mapping until tested.

C/C++ ABI boundary:
- Use integer and pointer arguments initially; avoid passing floats across the generic-C / FPU-C++ boundary until the target ABI has been demonstrated by a compile/link/runtime test.
- Keep constructors, placement-new, configuration, resource preparation and reset outside the audio interrupt.
- No heap allocation, locks, exception handling, RTTI, dynamic global constructors or unbounded work in render.
- Preserve the current C unity build path while introducing a separate explicit C++ object list and runtime only after a toolchain smoke test succeeds.

## Event and voice-lifecycle rules

The adapter must be validated against all of these cases:

- First note into an idle part.
- Retrigger of the same note/voice.
- Legato pitch change.
- Polyphonic note-on and note-off.
- Voice steal initiated by another part.
- Voice release and reuse.
- Track mute and all-notes-off.
- Engine switch during a ringing tail.
- Preset/model change while notes are held.
- Two Rings tracks receiving simultaneous and interleaved events.

The key invariant is ownership: only events belonging to the selected Rings track may retrigger, damp, retune or otherwise mutate the one Rings Part. Other tracks and their voice steals must not mutate it.

A design choice is still required for how the eight global voice slots map into Rings' own resonator/strummer model. Compare at least:
- one Rings `Part` per track, with Felucca voices represented as excitation events; and
- one Rings voice/processor state per allocated Felucca voice, if the upstream DSP semantics and resource cost support it.

Choose by source inspection and audio tests, not by naming similarity.

## Product direction update (2026-11-28)

The two-Rings proposal in earlier sections is superseded by `docs/SINGLE_RINGS_MARBLES_ROUTING.md`. The selected design has one Rings Part + one Strummer + one Clouds processor + one Marbles system. This update changes the product's resource target, not the upstream Rings DSP semantics or the need for a persistent part-level audio adapter.

## Resource and scheduling gates

Measure target compiler sizes and linked allocations for:
- the one Rings runtime slot;
- one slot plus full Clouds;
- one slot plus Clouds, Marbles routing, current effects and MIDI sync.

Report POOL, ordinary RAM, stack, flash image and worst-case block CPU separately. Include Strummer state, wrapper scratch buffers, any resampling history and all Rings auxiliary state. The single-instance case is the acceptance baseline.

The current linker map reserves 72 KiB for ordinary RAM and 360 KiB for POOL, with build checks requiring at least 4 KiB RAM and 8 KiB POOL spare. These headroom checks are hard gates, not targets to consume. A linker success that leaves less headroom is a failed profile.

## Acceptance criteria

- The selected track plays the one Rings Part while other tracks continue to play their own engines.
- Rings parameters and preset data remain owned by that track.
- Note-off, steal, mute, retrigger and engine-switch events are handled without corrupting the Rings tail or other tracks.
- The one instance remains stable during long sustained/ringing passages.
- The single-instance resource and worst-case CPU report passes the documented headroom and audio deadline requirements.
- Existing non-Rings engines, sequencer, MIDI input and current effects remain functional.
- Any omitted Rings model or altered behaviour is documented visibly and in the source patch manifest.

## Next implementation steps

- [ ] Locate and inspect the exact engine interface header from the checked-out Felucca-Engines submodule.
- [ ] Inspect every voice allocator/render callback path and confirm the exact global-budget behaviour with the existing tests.
- [ ] Inspect pinned Rings `Part` and `Strummer` semantics and select the voice/event mapping; prove the per-track processor/per-voice callback bridge before implementation.
- [ ] Confirm the target C++ compiler and ABI with a standalone smoke build.
- [ ] Implement the isolated C ABI wrapper and host-side adapter tests.
- [ ] Measure dedicated per-part Rings state before adding it to the live engine table.
- [ ] Integrate only after two-instance isolation and resource tests pass.


## Pinned Rings DSP semantics: decisive adapter constraints

Inspected upstream `pichenettes/eurorack` at pinned commit `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`:

- `rings::Part` is a **per-instrument resonator processor**, not a per-note oscillator. One Part owns up to four internal resonator voices, excitation filters, pluckers, DC blockers, note filtering and limiter. The upstream reverb member is removed by this project's approved five-model adaptation.
- Its `Process(performance_state, patch, in, out, aux, size)` accepts an excitation input block and emits two output channels. It internally selects/rotates its active resonator voice when `performance_state.strum` is asserted.
- `PerformanceState` is block-level: `strum`, `internal_exciter`, `internal_strum`, `internal_note`, `tonic`, `note`, `fm`, and `chord`. `Patch` carries `structure`, `brightness`, `damping`, and `position`.
- `Strummer::Process` consumes an optional excitation signal and updates the block-level strum event. It can derive strums from note changes or input onsets depending on internal/external settings.
- The pinned source sets Rings `kMaxPolyphony = 4` and `kMaxBlockSize = 24`; the FM-1 host's control blocks are 32 samples. The adapter must split host blocks into bounded Rings chunks (e.g. 24 + 8), or deliberately establish a different supported block/rate contract. It must not pass 32 samples into fixed 24-sample Rings scratch arrays.
- The upstream Rings DSP is designed around 48 kHz in this revision, while the current Felucca-derived FM-1 audio clock is approximately 44.1 kHz. Rate adaptation or a verified rate-specific build is required; simply changing a constant without validating filters, delay lengths, pitch and timing is not acceptable.

### Consequence for two independent Rings instances

The correct first architecture is **one Rings `Part` + one `Strummer` + one performance/patch state + one set of scratch storage per FM-1 track assigned RINGS A or RINGS B**. These are independent processors with their own internal four-resonator polyphony. The host's eight-note allocator remains the global input/event/voice budget; do not allocate a separate full host voice pool for each Rings instance.

The host note lifecycle should be adapted into block-level Rings performance events:
1. On host note-on/retrigger, update that track's note, velocity/excitation level and pending strum event.
2. On note-off, update the track's gate/strum policy without destroying resonator tails.
3. At the track's audio block, prepare the excitation buffer and performance state, run Strummer once for that instance, then process its Rings Part in chunks no larger than 24 samples.
4. Mix its stereo `out/aux` result into the track bus, preserving both outputs for independent routing.
5. Keep the Rings Part alive while resonator tails continue, including when no host note voice is currently active.

This avoids the incorrect design of creating a separate Rings Part per Felucca `voice_t`. It also means the engine adapter needs a persistent per-track runtime and a reliable way to receive note events and render a per-track tail. The current `engine_t.post` hook is a plausible tail/render point, but its exact call conditions and output ownership must be verified in `voice.c` before implementation.

### Still to prove before coding

- [ ] Exact ordering and call conditions of `block`, per-voice `render`, and `post` in host `voice.c`.
- [ ] How note-on/off/retrigger events are exposed to a per-track runtime without relying on a voice slot that can be stolen or reused.
- [ ] Whether per-track Rings state can be reserved outside the transient `ENG_MEM_PART` overlay without exhausting linker pool/RAM.
- [ ] Correct 44.1-to-48 kHz treatment and 32-to-24 chunk scheduling, including excitation alignment and stereo latency.
- [ ] Per-instance resource measurement for two Rings Parts, with all auxiliary state and no dedicated Rings reverb buffers.
- [ ] Regression tests for two simultaneous notes/instances, voice stealing, note-off tails, and independent parameter/model changes.


## Host render lifecycle verified in `firmware/src/voice.c`

The track render path confirms the following order for each control block:

1. It calls `engine_t.block(track)` once before iterating active host voices.
2. It calls `engine_t.render(track, voice, ...)` once for each active host voice that reaches the render stage.
3. It calls `engine_t.post(track, out, n)` once after the voice loop, regardless of whether any host voice rendered; the return value contributes to the track's active/tail count.

This is an important enabling detail: `post` can keep a persistent per-track Rings Part processing resonator tails when all host note voices have been released. However, it does **not** solve event delivery by itself.

### Adapter event bridge candidate

- Use `note_on` as the host note-on/retrigger event to update a fixed-size per-track event mailbox (note, velocity, gate/trigger, pitch bend/modulation snapshot as appropriate).
- Use `block` to consume the mailbox once per block and prepare the Rings performance state, excitation and strum decision.
- Use `post` to process the persistent Rings Part and add its stereo output to the track's output bus, including tails.
- Do not render the same Rings Part from every host voice's `render` callback; that would multiply processing and potentially trigger it several times per block.
- Note-off must be observed separately. The host voice's gate transition and release lifecycle must be traced to determine a safe bounded event hook; a one-shot note-on mailbox is not sufficient for correct internal/external strummer behaviour.
- The `post` callback receives the track's mono `out` buffer, not a dedicated stereo pair. The second Rings output therefore needs a separately allocated track stereo/aux bus or a documented routing extension. Do not silently collapse the aux pickup if independent stereo/dual-output routing is a product requirement.

The `post` callback is called after voice rendering and receives the same block length `n`; Rings processing must still obey its 24-sample maximum chunk size and the verified FM-1 sample-rate strategy above.


## Note-off and voice-steal lifecycle verified

The host's `trk_note_off(track, note)` releases matching voices by setting `gate = 0` and `stage = 3` (release). `trk_all_off` does the same for every active voice. The global allocator can also call `voice_kill`, setting `gate = 0` and `stage = 4` for a one-block fade before the voice becomes inactive.

There is no engine-level `note_off` callback in the pinned Felucca engine ABI. Therefore, a Rings adapter must not pretend the engine interface provides one.

A viable source-level approach is:
- `note_on` captures each new note/retrigger into a bounded per-track event queue or latest-event mailbox.
- At the next `block`/post stage, the adapter scans the track's fixed `v[NVOICE]` array for current `active`, `gate`, `note`, and velocity state to determine held-note and release transitions.
- A fixed per-track snapshot of the previous block's voice gates/notes detects note-off, all-off, voice steal and retrigger transitions without heap allocation.
- When no host key remains held, Rings' internal resonator state is allowed to ring out naturally; note-off must not hard-reset the Part; resonator tails must ring out naturally.

The snapshot must distinguish a released voice from a voice that has been stolen/reused for a new note in the same block. Tests must include same-note retrigger, rapid legato transitions, mono fallback, poly release, all-notes-off and global voice-budget stealing.

This approach is still a design proposal until the adapter code and tests exist, but the host data required to implement it is available through the `track_t` passed to the engine callbacks.



## Stereo output integration: current mix-path audit (2026-11-23)

A source inspection of `firmware/src/fx.c` establishes the current output topology:

- `track_render()` produces one mono block per track.
- `mix_part()` applies the track's DIST/INSERT/mute path, then level, pan and mono chorus/delay/reverb sends.
- The dry mix accumulators are stereo (`mix_l`, `mix_r`), but the three shared send buses are mono.
- With CPU2 enabled, each core owns a `mixsum_t` containing stereo dry sums and mono send sums. The two sums are merged before the shared FX/master path.
- The current engine `post(track, out, n)` callback receives only the mono track buffer. It cannot directly return Rings' native `out` and `aux` stereo pair.

Therefore, the Rings adapter must not simply add both Rings channels together in `post()` and claim stereo output or independent module ports. That would discard the original two-output behaviour and make later patch routing impossible.

### Required extension before live Rings audio integration

Introduce a bounded stereo processor-output path at the per-track mix stage:

1. Keep the existing mono engine callback path unchanged for existing engines.
2. Add an explicit optional stereo post-processor callback or equivalent per-track stereo result contract. It must run once per track/block, not once per host voice.
3. Give the stereo processor separate left/right scratch or bus buffers whose lifetime and ownership are explicit. Do not alias the mono `out` buffer or another track's scratch.
4. Preserve Rings' native two outputs as distinct left/right signals through level, pan and master mixing. Define how pan is applied without destroying the module's stereo width.
5. Keep the normal track mute/level behaviour predictable. Decide explicitly whether existing mono DIST/INSERT processing is bypassed, adapted to stereo, or applied before/after the Rings processor; do not silently collapse the pair.
6. If the patch graph exposes the two outputs as separate ports, connect those exact buffers to the graph. A visible cable must select a real signal, not a UI-only route.
7. Extend the CPU2 `mixsum_t` ownership/merge path so stereo module output is accumulated safely whichever core renders that part. Do not let both cores write the same scratch or accumulator.
8. Add regression tests for mono-engine bit-for-bit compatibility, Rings stereo separation, pan/level/mute, simultaneous RINGS A/B isolation, CPU2 on/off equivalence, and output clipping/headroom.

A practical first implementation may keep Rings' stereo pair as a dedicated post-track bus and mix it into the existing stereo dry sums. That is preferable to forcing it through the mono track buffer. The exact callback signature and effects order must be settled against the engine ABI before coding.

### Verified current limitation

The existing Felucca engine ABI has only the mono `post(track, out, n)` hook. A separate stereo hook is a host ABI extension, not an existing capability. This is an implementation requirement for faithful Rings output, not a claim that the stereo path already exists.


## Approved five-model Rings scope (user decision, 2026-11-23)

Both independent instances expose exactly these five original Rings resonator models:

1. Modal
2. Sympathetic Strings
3. String
4. FM Voice
5. Quantized Sympathetic Strings

The original String-and-Reverb model is deliberately excluded. Its dedicated Rings reverb object, processing path and 64 KiB backing buffer per instance are not part of this product. Do not allocate a Rings reverb buffer, expose a String-and-Reverb model selector, or describe this as a complete six-model Rings port. This is an adapted five-model Rings port; the retained five model algorithms remain subject to their fidelity requirements. The firmware's shared effects and the separate Clouds processor remain available elsewhere in the signal chain.

The no-reverb source adaptation must remove the Reverb member and its initialization/processing safely; passing a null buffer to the original unconditional initialization is not safe. The source patch must also remove the excluded model's special-case render behaviour and clamp model selection to the five retained enum values.


## Production note-event timeline audit (2026-12-16)

The current feature branch has bounded, host-tested data structures for source-separated Rings note groups, but they are not yet the production event path. The following distinction is important when resuming integration work.

### What is currently connected

- `firmware/src/seq.c` defines the CPU1-owned `ric_rings_note_events` batch and resets it at the start of `events_block()`.
- `input_on_at()` and `input_off_at()` append individual keyboard/MIDI note transitions when the destination is the live Rings part and the arpeggiator is off.
- MIDI input has a captured block-relative offset in the FM-1 runtime path. The non-runtime/host path currently supplies offset zero.
- Keyboard `input_on()` and `input_off()` still supply offset zero. The optional `FM1_INPUT_LAT` instrumentation measures scan-to-DAC timing, but that measurement is not yet converted into a trustworthy per-key sample offset.
- The legacy event batch is not consumed by the C++ Rings wrapper. The C++ wrapper's exported `ric_rings_process_events()` accepts only up to two `ric_rings_strum_event_t` events and forwards them to upstream `Part::ProcessWithStrumEvents()`.

### What is not yet connected

- `firmware/src/rings_event_transaction.h` defines separate MIDI, keyboard, sequencer, arpeggiator and strum lanes, with a stable merged cursor. The transaction has host tests, but the only C++ storage instance is reserved under `RIC_RINGS_ONLY` for a link/memory checkpoint; its source comment explicitly says producers and the audio consumer are not wired.
- `seq_step()` still calls `trk_note_on()` / `trk_note_off()` directly. It expands note steps, chord pitches and lane hits, maintains slide/tie state, and handles ratchet repeats. Those semantics must be preserved when producing note groups.
- `arp_fire()`, `arp_chord()`, `arp_off()` and `arp_chord_off()` still call the legacy voice API directly. Arpeggiator timing can advance through internal or segmented external-clock paths, so a safe sample offset must be derived from the actual segment position, not guessed as zero.
- `seq_tick()` advances a track's phase over the supplied block/clock segment and may process multiple step boundaries, nudges and ratchets. Its current calls into `seq_step()` do not carry an audio-block sample offset. The external-clock segment helper receives elapsed sample spans, but its sequencer/arp calls currently receive grid advances rather than a unified sample-offset event cursor.

### Integration constraints

1. Do not feed note groups into `ProcessWithStrumEvents()`: that API represents strummer triggers, not general note-on/off or chord operations.
2. Preserve chord grouping and same-sample ordering. A set of individual note events cannot safely be regrouped merely because they share an offset; that could merge independent keys or MIDI sources.
3. Preserve current keyboard/MIDI overlap suppression and note ownership. Do not add a global pitch refcount or owner ID until the existing keyboard, MIDI, sequencer, arp, tie, slide and steal semantics have been mapped together.
4. Extend the producer timeline so each event carries a verified offset within the current audio block, including events crossing multiple sequencer/arp boundaries. Keep the exclusive block-end rule: an event exactly at the end belongs to the next block.
5. Define one bounded production transaction instance with explicit CPU1 ownership and overflow/fail-closed behaviour. Do not expose the diagnostic-only storage as if it were live.
6. Add a general note-group consumer to the Rings adapter (or a separately verified upstream interface) that applies note/group state at offsets while retaining one persistent `PerformanceState` and `Patch` per Rings instance. Keep strum triggers as a distinct action.
7. Keep `FELUCCA_RIC_RUNTIME` disabled until the producer timeline, consumer, note releases, parameter snapshots, stereo routing, sample-rate/block adaptation and target budget are all validated together.

### Recommended implementation order

- [ ] Build a host-tested adapter from the existing keyboard/MIDI producer state into source-separated note groups without changing audible legacy behaviour.
- [ ] Add exact internal-clock sequencer offsets for step start, nudge, ratchet and gate release; prove the existing sample-offset helpers against the actual `seq_tick()` phase arithmetic.
- [ ] Add external-clock segment offsets while preserving MIDI FIFO and tempo-change boundaries.
- [ ] Add arpeggiator note/chord onsets and gate releases using the same block-relative timeline.
- [ ] Add ownership/overlap tests for keyboard + MIDI + sequencer + arp, including same-pitch overlap, slide/tie, chord release, panic and voice steal.
- [ ] Only then connect the transaction to a general Rings note-group consumer and run targeted host, target-cost and firmware-build checks.

This audit records source-verified gaps; it does not enable runtime or change audio behaviour.


### Sequencer/ARP timing details confirmed in source

A second pass through `seq.c` confirms why the existing offset helpers are not yet sufficient to wire the producers:

- Internal-clock `seq_tick(t, n)` adds the whole block's sample count to `seq_pos` before processing due NUDGE/TIME events and step boundaries. It can cross several steps in one call, and `seq_ratchet()` is evaluated only after the step-boundary loop. The producer therefore needs a segment walker that retains the pre-block phase and emits each step, NUDGE/TIME, ratchet and gate transition at its actual cumulative sample offset; reading the final `seq_pos` alone loses the earlier positions.
- The existing `ric_seq_internal_segment_offset()` and `ric_seq_internal_due_offset()` helpers correctly express exclusive segment ends, cumulative block offsets and due-at-segment-start behaviour, but they do not reconstruct the step/ratchet timeline. They are primitives for that refactor, not proof that the current sequencer is sample-positioned.
- Sequencer gate release is currently block-quantized: `seq_tick()` checks `seq_off <= n` and calls `seq_release()` before advancing the phase. A production event stream must instead emit the release at the exact remaining-gate offset when it falls inside the block, while deferring an expiry exactly at the block end to offset zero of the next block.
- Internal `arp_step(t, n, n)` counts both arp phase and gate in samples, but it decrements the old gate before advancing the phase and calls `arp_fire()` only after its whole-block phase update. Its onset and release positions therefore also need explicit event scheduling, including multiple arp boundaries in one block.
- External-clock `rings_external_clock_segment(grid_n, gate_samples)` deliberately has two different time domains: sequencer/arp phase advances by MIDI-grid units, while stopped-transport arp gates may advance by elapsed audio samples. `seq_tick()` additionally runs `midi_grid_advance()` on the grid advance. Do not pass `grid_n` to the internal sample-offset helpers or treat it as an audio sample count.
- External `arp_external_due()` can fire multiple arp notes while consuming its accumulated MIDI-grid phase, then evaluates gate expiry in that grid-phase domain. A correct event timeline needs a mapping from each clock-segment's grid progress to the corresponding captured sample interval, with tempo/transport boundaries preserved in FIFO order.

Implementation implication: refactor the existing sequencer/ARP state machines to expose bounded due events as they cross each internal or external segment, rather than attempting to infer timestamps after the current state has already advanced. Keep legacy voice calls as the audible path until a parallel producer has passed equivalence tests for note order, chord grouping, tie/slide, nudge, ratchet, gates, tempo changes, transport stop and panic.

### Sequencer/ARP refactor boundary: preserve one state-machine execution

A further inspection of `seq_step()`, `seq_play()`, `seq_nd_due()`, `seq_nd_start()`, `seq_ratchet()`, and `arp_fire()` identifies a constraint for the eventual timeline refactor:

- These functions are not pure event calculators. They mutate pattern/transport state, consume random values for step chance, ratchet and random ARP modes, update held-note/tie/slide state, apply motion locks, update recording state, and then call the legacy voice API.
- Running the existing functions once to preserve audible output and a second time in a parallel "dry-run" producer would not be equivalent. It could consume RNG twice, advance ARP walk/index twice, apply motion/recording twice, and make the event stream disagree with the sound.
- Do not duplicate the sequencer or ARP state machine in a separate timestamp calculator. Do not call `seq_step()` or `arp_fire()` speculatively to discover what they would emit.

The safe refactor seam is a single execution with an explicit note-event sink:

1. Keep the existing state transitions, chance decisions, pitch expansion, chord construction, tie/slide bookkeeping, ratchet bookkeeping, recording and modulation-lock ordering in one execution.
2. Replace only the terminal note/voice side effects with a narrow emission interface that receives the already-decided note-group action and its current segment-relative sample offset.
3. In the compatibility phase, the sink must still invoke the existing `trk_note_on()` / `trk_note_off()` path in exactly the existing order. A parallel test sink may capture the same decisions for equivalence tests, but it must not cause a second state-machine execution.
4. For a NOTE step, emit the complete post-quantization, post-deduplication chord as one sequencer group. Lane hits remain explicit note members/actions under the existing track semantics; they must not be mistaken for Rings strums.
5. For a ratchet repeat, preserve the existing single `seq_ratchet()` dispatch per `seq_tick()` call and its current chance/step re-read semantics. The repeat's event offset must be calculated from the phase segment in which the repeat becomes due, not inferred from the final `seq_pos`.
6. For ARP, make the same one-pass change at the point where `arp_fire()` has selected its note or chord and where `arp_off()` releases the previous event. Preserve the random draw count, ARP index/walk updates, chord ordering, recording calls and note-off-before-note-on order.
7. If the bounded event sink overflows or rejects an event, fail closed for the Rings transaction, but continue the legacy audible path during the migration. Never partially publish a chord or suppress a legacy note because the diagnostic Rings sink is full.

This gives the timeline implementation one authoritative state-machine pass and makes legacy-vs-captured event equivalence testable without perturbing musical behaviour. It is still a design constraint; no note dispatch or runtime wiring is changed by this documentation update.

### Note-dispatch call-site audit for the single-pass sink

The current terminal dispatch sites in `seq.c` were enumerated to avoid missing an audible transition when the sink is introduced:

- Keyboard/MIDI input: `input_on_at()` stages a one-note event before routing to recording, ARP-held-key state, or `trk_note_on()`. `input_off_at()` suppresses a release while another MIDI channel still holds that pitch, then updates recording/ARP state and calls `trk_note_off()`. This suppression must remain ahead of both legacy and Rings event dispatch.
- Sequencer: `seq_release()` releases the currently owned `seq_notes[]`; `seq_step()` first releases old notes when not sliding, emits new notes in the post-quantization/deduplicated order, selectively releases notes not retained by a slide, then rebuilds `seq_notes[]`. A captured onset is therefore a chord group, but the release side may be a group or a set of retained-vs-removed pitch operations depending on slide state.
- ARP single-note mode: `arp_fire()` advances `arp_idx`, selects the note (including random/walk modes), calls `arp_off()` for the previous note, consumes the probability RNG draw, and conditionally records/starts the selected note. The selected pitch must be captured only after those decisions.
- ARP chord mode: `arp_chord()` constructs up to four octave-adjusted pitches, suppresses repeated top-clamped pitches, records each pitch, and starts them in list order. `arp_chord_off()` releases the three secondary chord slots in slot order; `arp_off()` then releases the primary note. Capturing each pitch as an unrelated event would lose chord atomicity and make partial publication possible.
- ARP silence/removal paths: `arp_silence()`, `arp_off()`, `arp_chord_off()`, and the held-key removal paths are not interchangeable: recording release differs, and some paths deliberately do not record. The event sink must observe the actual decided release operations without moving or duplicating recording calls.

Two timing details constrain the eventual segment walker:

1. Internal `arp_step()` applies the old gate countdown against `gate_n` before adding `n) to `arp_pos`; if the gate expires in this block, the current implementation releases at the beginning of its call, not at its exact in-block sample. A sample-accurate refactor must split the segment at gate expiry and preserve release-before-fire ordering when both are due at the same boundary.
2. External `arp_external_due()` consumes every due MIDI-grid interval and calls `arp_fire()` for each one, then checks/decrements the gate using the residual grid phase. A correct sample timeline must map each due grid threshold and the gate threshold back through the same captured clock segment. It must not move gate evaluation ahead of due note fires or reinterpret residual grid phase as elapsed audio samples.

The first safe code change should therefore be a sink at the existing decision points, not a global interception of every `trk_note_on/off` call. A global interception would also capture unrelated engine/UI/panic operations and would lack the sequencer/ARP grouping context. Keep note recording, held-key ownership, and legacy dispatch in their current order while the new sink is diagnostic and fail-closed.
