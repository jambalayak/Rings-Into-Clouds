# Rings note-owner integration plan

Status: design/audit note for `feature/marbles-complete-generator`. The owner-aware
note-group transaction is host-tested and staging-only. It is not connected to
the live mixer or Rings renderer.

## Identity rules

Owner IDs are local to a source lane; the same numeric ID in MIDI and keyboard
is independent.

- MIDI: `channel * 128 + source_note + 1`, covering 1..2048. Identity is the
  original channel/note pair, not the routed track or any chord-expanded pitch.
  All pitches produced by one MIDI chord share that owner.
- Keyboard: physical key index + 1, covering 1..27. Two keys that map to the
  same pitch must remain independent. Chord tones from one key share its ID.
- Sequencer: allocate a new ID for a fresh note chain. Retain it through TIE,
  SLIDE continuation and all RATCH repeats. A repeated articulation is an
  explicit RETRIGGER, not another owner. A REST, gate end, failed step or
  transport stop releases the chain's pitches.
- ARP: allocate one ID per fired output event. All tones of an ARP CHORD share
  it. Keep it until gate expiry, next ARP event, ARP silence, or the applicable
  stop/reset action.

The sequencer and ARP allocators are source-local, skip zero on wrap, and must
only allocate at owner creation. Callers—not the allocator—retain IDs across
the lifetime rules above.

## Producer handoff facts

### MIDI

`midi_note_event(ch, source_note, ...)` already has the required physical
identity. `midi_play` expands a chord and `midi_release` recovers the exact
tones from `mchord`. Repeated note-on first releases the old press, then starts
the replacement; sustain pedal defers that release. Routing/panic cleanup in
`midi_forget_track` invalidates the stored MIDI ownership.

A future transaction adapter must stage the complete source-owner chord ON/OFF,
even when legacy dispatch is suppressed because another source already holds a
pitch. The existing `input_on_at`/`input_off_at` path records only audible
transitions and therefore is not a complete ownership stream.

### Keyboard

`key_on(k, ...)` and `key_off(k, ...)` know the physical key and its saved
`kb_chord[k]` tones. Stage one chord group per key press/release, including
pitches that are already held by MIDI or another key. Preserve current audible
suppression and MIDI-out behaviour in the legacy callback.

Keyboard sample timing is currently represented at block offset zero. Do not
invent a scan-to-DAC offset; measure and validate it first.

### Sequencer

`seq_step` owns the active pitch set in `seq_notes`. A non-slide step releases
the old set before starting the new one. A slide continuation starts the new
set, retains common pitches, and releases pitches absent from the new set.
TIE steps extend the current gate without a new onset. RATCH repeats call
`seq_step` with `SEQ_REP` and must retain the same owner while marking the
re-articulation explicitly.

The existing segment walker is still a planner, not the production caller.
Production staging must use its exact sample offsets for step, NUDGE, gate and
ratchet events; reading final `seq_pos` after the block is insufficient.

### ARP

`arp_fire` first ends the previous output, then emits one note or a chord.
`arp_off` and `arp_silence` have different recording semantics but both end
the audible owner. Internal and external clock paths use different phase
domains; external clock segments carry MIDI-grid progress separately from
elapsed sample counts. A production timeline must preserve those boundaries
and can contain multiple ARP onsets/releases in one audio block.

## Ownership storage and safety

Do not use the current 64-entry host ownership ledger as the production
representation for all MIDI owners. MIDI can have 16 channels x 128 source
notes (2,048 possible identities); the existing firmware already tracks that
state in `midi_notes`, channel ownership counts and `mchord`. Keyboard state
is already indexed by 27 physical keys. The production adapter should reuse
these producer records and emit owner-aware groups rather than duplicate all
held-source state in a second fixed-size ledger.

The event transaction currently reserves 128 MIDI, 27 keyboard, 45 sequencer,
14 ARP and 2 strum entries. With the 12-byte owner-aware group, its audited
maximum storage is 2,598 bytes. It is a block-local timeline, not a long-lived
owner database. Check target RAM again if it becomes a live static object.

**MIDI capacity is not yet safe for producer integration.** The 128-entry MIDI
lane covers the 64-packet input queue when every repeated note-on produces one
release plus one onset. It does not cover sustain-pedal fan-out: one
`midi_pedal_up` can release up to 128 source notes on a channel, and up to 16
channels can be released in one block (2,048 owner releases). The current lane
would overflow and poison the whole transaction. Before staging MIDI producer
events, add a compact, sample-positioned bulk-owner release representation (or
another proven bounded encoding) for pedal-up and route/panic cleanup. Do not
increase the lane blindly or allow a truncated prefix to reach a consumer.

## Integration gates

1. Add source-owner group staging while preserving legacy audible callbacks.
2. Add producer tests for MIDI channel overlap, keyboard physical-key overlap,
   sustain/replacement, chord expansion, sequencer tie/slide/ratchet, ARP chord
   gate expiry, and panic/route cleanup.
3. Add exact sample-offset production walkers for sequencer and ARP and verify
   ordering against the legacy control flow.
4. Add a consumer that applies owner transitions while preserving POLY,
   MONO, LEGATO and UNISON voice semantics, including voice stealing.
5. Verify parameter/patch snapshots, strum ordering, all release paths and
   audio routing. Run focused host tests and target-cost/memory checks.
6. Only after those gates pass may runtime routing be considered. Keep
   `FELUCCA_RIC_RUNTIME` disabled until separately approved and validated.

No producer handoff, audio route, renderer activation, firmware release or
hardware action is authorized by this design note.
