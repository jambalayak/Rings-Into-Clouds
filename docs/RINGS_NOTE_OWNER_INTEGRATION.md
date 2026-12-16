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

The event transaction reserves 128 MIDI note groups, 64 compact MIDI bulk
release masks, 27 keyboard groups, 45 sequencer groups, 14 ARP groups and 2
strum entries. A bulk mask is 20 bytes: sample offset, MIDI channel and a
128-source-note bitmap. The MIDI group and bulk streams retain one shared
insertion order so a pedal-up or route release stays ordered against note
events at the same sample. The combined MIDI action bound is 144: at most 128
groups from the 64-packet input queue (a repeated note-on can release and then
start) plus 16 channel route-owner changes at block start. The MIDI bulk lane
has 64 slots; its producer must emit at most one non-empty mask per effective
channel transition and poison the entire MIDI lane on any bound violation.
This is still a block-local timeline, not a long-lived owner database. The
eventual consumer must retain each active MIDI owner's saved pitch group so a
bulk mask can release that exact owner without rebuilding chords from current
patch settings. A compact host-tested model uses a 256-byte active-owner bitmap
for all 2,048 channel/note identities, 128 16-bit output-pitch owner counts,
and at most 24 saved chord exceptions of 8 bytes each, for 704 bytes total. Ordinary single notes derive their pitch
from source note; only chord or scale-transformed groups consume exceptions.
The 24-entry bound matches producer MCHORD_N: when all chord records are in use,
the producer falls back to the source note rather than creating another
transformed group. The per-pitch counters report whether another MIDI owner still holds a
pitch after any individual or bulk release; bulk release resolves each
source-note bit to its saved ON pitch set. This helper is a host-tested design model only; it is not connected
to MIDI producers, the live renderer, or audio routing. The current transaction
is approximately 4.3 KiB; measure the
actual target layout again before making it a live static object.

**MIDI bulk release encoding is implemented as a host-tested transaction
primitive, but is not connected to producers.** The 128-entry ordinary MIDI
group lane covers the 64-packet input queue when every repeated note-on
produces one release plus one onset. Sustain-pedal fan-out and route changes
use the separate 64-entry, sample-positioned 20-byte bitmap descriptor lane.
A descriptor represents all source-note owners released on one channel at one
sample offset. The shared MIDI insertion-order sequence preserves FIFO order
against ordinary groups at the same offset, and any overflow poisons both MIDI
representations atomically. The current bound assumes at most one non-empty
descriptor per channel per effective route/pedal transition in a block; this
must be verified against the eventual producer call sites before integration.
Panic and track-forget paths still need explicit transaction semantics, because
they may require a renderer-wide all-off in addition to owner cleanup. Do not
allow a truncated prefix to reach a consumer.

### Keyboard owner storage

The keyboard's 27 physical keys already have source-local identities and the
producer retains each key's exact chord in `kb_chord[27][4]`. A compact
host-tested consumer model mirrors that bound: a four-byte active-key bitmap,
27 saved note counts, 27 four-pitch snapshots and 128 per-pitch owner counters.
It occupies 267 bytes. Key-up resolves the saved key-down chord, so remapping
the keyboard or changing chord settings while a key is held cannot alter the
release. The model also proves that all 27 keys can share one output pitch and
that releasing one key leaves the other 26 owners counted. It remains a host
model and does not duplicate or replace the production `kb_chord` state.

### Voice-mode constraints from the current renderer

The consumer cannot treat a pitch owner transition as a simple call-through to
`trk_note_on` / `trk_note_off`:

- **POLY:** every `trk_note_on` calls `voice_start`. A same-pitch call
  reuses and retriggers the existing voice rather than allocating a second
  simultaneous voice. `trk_note_off` gates every active voice on that pitch.
  Therefore a release from one owner can still kill a pitch another owner
  holds unless the consumer coalesces owner transitions.
- **MONO:** the renderer keeps a pitch stack with up to eight distinct pitches.
  A repeated pitch is removed and reinserted; MONO retriggers, while priority
  modes can ignore a note that does not win. A final owner release must be the
  only release allowed to remove that pitch from the stack.
- **LEGATO / UNISON:** the same mono pitch stack determines fallback and glide.
  A duplicate owner must not accidentally remove a pitch still held elsewhere.
  Explicit retrigger handling must preserve the existing mode's gate/glide rules.
- **Voice stealing:** a stolen voice does not mean its source owner has ended.
  Keep ownership until the source's real release; do not synthesize an early
  note-off just because a voice was stolen.
- **Engine switching:** notes can be queued in the renderer's four-entry
  `xp_note` list while an engine change completes. Owner release must remove
  the queued pitch as well as any sounding voice.

There is also an existing input asymmetry that must not be silently changed
during migration: MIDI note-on suppresses a pitch already held by MIDI or a
keyboard key, while keyboard note-on suppresses only another keyboard key.
Keyboard note-off then passes through `input_off_at`, which defers the release
if MIDI still owns the pitch. A keyboard press over an already-held MIDI pitch
can therefore rearticulate the renderer even though a MIDI press over a held
keyboard pitch does not. Sequencer and ARP call the voice functions directly
and bypass those input-level duplicate checks. Host tests should explicitly
pin these legacy differences before any production ownership adapter changes
them.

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
