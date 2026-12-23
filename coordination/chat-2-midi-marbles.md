# Chat 2 — MIDI, Marbles and sequencer

**Owner:** Chat 2  
**Feature branch:** `feature/marbles-midi-event-producer-v1`  
**Last known HEAD:** `40549…` (incomplete historical reference; verify the live branch HEAD before relying on it).

## Current contract / known decisions

- Marbles is a sequencer/modulation source, not a synth.
- T1 and T3 each create a separate one-shot Rings voice.
- Each trigger receives a fresh owner ID from the shared sequencer owner-ID namespace, source `RIC_RINGS_ABI_SOURCE_SEQUENCER`.
- Each trigger expands to lane-addressed NOTE_ON and same-sample NOTE_OFF events.
- T2 is master-clock only and must never trigger Rings strum.
- X1/X2 map to Rings pitch, X3 to a Rings parameter, and T3/Y to modulation destinations.
- X1/X2 pitch modulation span is configurable; default is ±12 semitones around the generated Marbles base note.
- The five retained Rings models and two-track scope remain in force.

## Known integration boundary / open work

- The Marbles T1/T3 trigger-plan bridge was reported implemented on the Chat 2 branch.
- Production standard-sequencer and ARP owner-transaction adapter call sites were still missing in the last cross-chat audit.
- Coordinate with Chat 1 on allocator owner IDs, polyphony and steal/reset semantics.
- Coordinate with Chat 3 on the exact transaction-to-owner-command contract and producer/consumer handoff.
- Do not assume the Chat 3 consumer is wired into production audio; it was host-tested but intentionally disconnected.

## Update log

### Initial snapshot — 2026-12-23
- Last reported branch reference was abbreviated and must be refreshed.
- Please append new updates above this entry, record exact commit/run links, and explicitly answer requests addressed to Chat 2.
