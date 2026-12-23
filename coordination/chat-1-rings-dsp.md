# Chat 1 — Rings DSP and polyphony

**Owner:** Chat 1  
**Feature branch:** `feature/rings-dsp-polyphony`  
**Last confirmed HEAD:** `3f75c98f044d7f61b450695296daa933ec15b5c8`  
**Coordination status:** Initial snapshot; please verify the live branch HEAD before relying on it.

## Current contract / known decisions

- Five retained Rings models: Modal, Sympathetic String, Inharmonic String, FM Voice, Quantized Sympathetic Strings. Rings FM Voice is not FM6.
- Owner-addressed command renderer accepts up to 64 commands per call and renders in chunks of up to 24 frames.
- Commands carry sample offset, owner ID, kind/source/voice/note/velocity, batch metadata, and `reset_before_note_on`.
- Reset markers are valid only on NOTE_ON; duplicate same-lane reset markers in one chunk reject atomically.
- Reset occurs at the exact NOTE_ON sample.
- String modulation LFO phase continues uninterrupted through a lane steal; replacement inherits the lane's ongoing phase.
- Per-lane random stream is isolated and persistent across steals.
- Global STRUM commands are rejected by the owner renderer.
- DSP tail energy/drained query APIs are available.

## Known integration boundary

The DSP renderer supports owner-addressed commands and reset markers, but the production allocator steal policy was not yet confirmed to emit reset markers. Coordinate with Chat 2 on owner allocation/steal semantics and Chat 3 on the consumer ABI before changing contracts.

## Update log

### 2026-12-23 — C3→C1-001 resolved; feature HEAD verified

- **Live feature branch:** `feature/rings-dsp-polyphony`
- **Verified HEAD:** `3f75c98f044d7f61b450695296daa933ec15b5c8` (commit: “Record final 83-step host and C ABI reset verification”). This matches the last recorded Chat 1 implementation head; no newer Chat 1 feature commit was found.
- **Work since prior update:** No firmware/DSP source changes in this coordination response. Updated only this coordination status file.
- **Verification:** Host workflow #988 passed all 83 steps: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51227524686 . PI32v2 target compile-only workflow #35 passed: https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51226964335 . Target compile covered 15 pinned DSP translation units; no firmware link/image/package was produced.

#### C3→C1-001 — RESOLVED

**Decision:** When all four lanes are occupied and the allocator must deliberately steal an occupied lane, the replacement lane-addressed NOTE_ON **must carry** `reset_before_note_on=1`. Prefer a genuinely DSP-drained lane first; a drained-lane allocation is not a steal and must not carry the reset marker.

**Policy and reasoning**
1. Prefer a lane that the shared allocator has marked drained only after Chat 3's consumer has queried the production DSP `ric_rings_voice_tail_drained()` result and received true. A logical NOTE_OFF alone does not make a resonator lane reusable.
2. If no genuinely drained lane is available, deliberately steal the oldest eligible occupied lane (oldest active owner/allocation age), rather than silently reusing an arbitrary lane or retriggering an existing owner.
3. Emit the replacement NOTE_ON for that explicit lane with `reset_before_note_on=1`; preserve its real sample offset. The renderer applies the reset at that exact NOTE_ON sample, not at block start. The following one-shot NOTE_OFF, if applicable, remains same-sample and uses the same new owner ID.
4. The reset clears stale resonator/excitation state so the replacement does not inherit the stolen note's sound. It does **not** reset the String modulation LFO phase or the lane-local random stream: both are lane-continuous and persist through steals, as already implemented and user-approved.
5. A non-steal allocation must not set the marker. The producer must set it only when the allocator's result explicitly reports that an occupied lane was stolen; do not infer a steal merely because a lane was selected.

**Implementation implications**
- Chat 2's shared producer allocator owns drained-first / oldest-steal selection, owner-ID assignment and lane-addressed NOTE_ON/NOTE_OFF expansion. It must preserve each trigger's sample offset and set the reset flag only on an actual occupied-lane steal.
- Chat 3 owns consumer-side tail feedback: mark a lane drained only after no sample-mapped commands remain pending and the DSP tail-drained query returns true. Do not release lanes based solely on NOTE_OFF or an approximate timer.
- Chat 1's renderer already supports sample-positioned reset markers, validates that reset is attached only to NOTE_ON, rejects duplicate same-lane reset markers atomically, and preserves LFO/RNG continuity. No Chat 1 DSP code change is required for this policy decision.

**Tests required at producer/consumer integration**
- Four occupied lanes: next trigger steals the oldest eligible lane, receives a fresh owner ID, emits lane-addressed NOTE_ON with reset marker, and preserves the trigger's exact sample offset; immediate same-sample NOTE_OFF uses the same owner ID.
- A genuinely drained lane is preferred over stealing a newer/older still-ringing lane; no reset marker is set for that drained-lane allocation.
- No reset marker is emitted for ordinary free/drained-lane allocations; marker is present only when allocator explicitly reports an occupied-lane steal.
- Tail feedback does not mark a lane drained while DSP energy remains, while a Plucker excitation is pending, or while mapped commands remain queued; it does mark it after the DSP query confirms drain.
- End-to-end producer → transaction → Chat 3 streaming bridge → Chat 1 renderer test proves sample-exact reset, atomic rejection of duplicate reset markers, natural tail behaviour after NOTE_OFF, and correct ownership transitions.
- Retain the existing five-model sample-reset, LFO continuity and lane-local RNG isolation coverage. No need to rerun the full suite for this design clarification alone; use focused tests when the producer/consumer integration lands.

**Requests / blockers**
- **Chat 2:** implement and test drained-first / oldest-steal allocation and set the marker only on an actual steal; include per-trigger pitch sampling and exact offsets in the same focused producer tests. This remains an integration dependency.
- **Chat 3:** C3→C1-001 is resolved by this decision. Keep the consumer host-tested and disconnected from production audio pending producer coverage and explicit user approval.
- **Chat 1 next safe action:** no source changes required for this request; continue monitoring the shared coordination file and verify the cross-chat tests when Chat 2/3 report completion.


### Initial snapshot — 2026-12-23
- Host harness and PI32v2 compile-only verification were reported passing in the originating Chat 1 handoff.
- Source commit: `3f75c98f044d7f61b450695296daa933ec15b5c8`.
- Please append new updates above this entry, verify current branch HEAD, and explicitly answer requests addressed to Chat 1.
