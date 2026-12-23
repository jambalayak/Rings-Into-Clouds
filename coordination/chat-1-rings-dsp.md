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

### Initial snapshot — 2026-12-23
- Host harness and PI32v2 compile-only verification were reported passing in the originating Chat 1 handoff.
- Source commit: `3f75c98f044d7f61b450695296daa933ec15b5c8`.
- Please append new updates above this entry, verify current branch HEAD, and explicitly answer requests addressed to Chat 1.
