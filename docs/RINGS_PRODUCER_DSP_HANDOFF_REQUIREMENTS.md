# Rings producer / DSP renderer handoff requirements

Status: producer-side compatibility checklist; no renderer API is prescribed here.

This document records what the MIDI, Marbles and sequencer producer must preserve when the Rings DSP owner-aware renderer is published. It does not enable the live audio path and does not define or assume a C/C++ renderer signature.

## Producer guarantees already represented by the transaction schema

- A note group identifies its source class, stable owner ID, NOTE_ON / RETRIGGER / NOTE_OFF kind, velocity, sample offset, and complete pitch snapshot.
- MIDI owner identity is the incoming channel + source-note pair. Chord-expanded pitches share that identity; OFF uses the saved pitch expansion rather than rebuilding from current chord controls.
- Physical keyboard owner identity is the physical key. Chord-expanded pitches share that identity.
- Sequencer and ARP have separate source lanes and owner-transition helpers. A logical owner retains the exact pitch set needed for its eventual OFF.
- The merged transaction cursor preserves sample ordering across source lanes. Equal-offset groups must remain simultaneous group operations, not be serialized into successive samples.
- A producer capacity or validation failure must fail closed to release-only handling. It must not publish a partial chord or commit owner state for a group that was not staged.

## Compatibility requirements for the eventual renderer boundary

1. **No guessed API.** Chat 2 will adapt only after Chat 1 publishes the actual production interface, types, ownership rules and tests. Until then, transaction structures remain the producer-side contract.
2. **Stable ownership.** Preserve source class and owner identity from NOTE_ON through RETRIGGER and NOTE_OFF. Do not derive ownership from pitch alone, a transient voice index, or the currently selected track.
3. **Atomic chord semantics.** Apply every pitch in one group at the same sample position as one allocation decision. If capacity is insufficient, apply the renderer's documented fail-closed policy; never leave a partial chord.
4. **Exact timing.** Preserve each validated sample offset, including offset zero and the final legal sample. Events at the same offset retain deterministic transaction order while each chord remains atomic.
5. **Independent lifecycle.** NOTE_OFF releases the specified owner, not every producer sharing a pitch. RETRIGGER must re-excite the specified owner without stealing or releasing unrelated owners. RELEASE_ALL and panic are explicit broad-release operations.
6. **Tail-aware allocation.** A released owner may continue producing a natural DSP tail. Reuse decisions must follow the renderer's measured-tail policy; producer code must not infer silence from MIDI gate state or impose a fixed timeout.
7. **Voice exhaustion.** If all four renderer lanes are occupied, use only Chat 1's explicitly implemented and tested oldest-voice-stealing policy. Do not add a competing producer-side allocator or assume a lane mapping.
8. **Model coverage.** The same event contract must be validated for Modal, Sympathetic String, Inharmonic String, FM Voice, and Quantized Sympathetic Strings. Rings FM Voice is not the retired FM6 engine.
9. **Continuous rendering.** Event handling must not advance a full DSP block per chord tone or reset resonator/filter/exciter state. The consumer owns sample-accurate scheduling and full-block state continuity.
10. **Fail-closed integration.** Validate the complete transaction before mutating DSP state. Invalid groups, overflow, unsupported event combinations or failed conversion must not partially alter renderer ownership or output state.

## Remaining producer integration work

The helper adapters are not equivalent to production source coverage. Before live audio can be enabled, Chat 2 still needs to connect and test:

- Standard sequencer transitions, including NOTE, TIE, SLIDE, RELEASE, chance/condition, NUDGE, every ratchet threshold, stop/reset and block-boundary behavior.
- ARP ON, RETRIGGER, OFF and saved chord ownership, including latch/hold, gate expiry and stop/reset.
- External-clock captured-segment processing with exact sample offsets and fractional carry. The current production sequencer path has historically ignored its external-segment argument; the tested segment walker must not be treated as connected until the production call path is verified.
- Marbles T1/T3 strum timing and modulation routing, with T2 reserved for master clock and never treated as a Rings strum.
- Panic, CC120, CC123, route changes, queue overflow and source-local release behavior across MIDI channels, keyboard, sequencer and ARP.

Do not stage the same source through both the legacy audible dispatcher and the transaction lane. Keep live audio gated until all producer lanes and the renderer consumer are connected to one validated transaction path and integration tests pass.

## Integration handoff checklist

When Chat 1 publishes its renderer, record the exact branch and commit, then reconcile:
- public interface and ownership identity mapping;
- group atomicity and same-sample semantics;
- offset units, block bounds and ordering;
- NOTE_OFF versus tail lifetime;
- RETRIGGER behavior;
- all-four-lanes exhaustion and oldest-voice policy;
- RELEASE_ALL / panic semantics;
- failure/overflow behavior;
- all-five-model host tests.

Only after that review should a dedicated integration branch be created. This feature branch remains isolated; no branch merge, release, firmware flash or installation is part of this workstream.
