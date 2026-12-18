# Rings Producer Adapter Integration Review

Date: 2026-12-18

## Scope and refs checked

This is a read-only review of the producer branch from the independent
`feature/rings-audio-consumer` workstream. No producer-owned source files were
modified.

- Audio branch reviewed: `feature/rings-audio-consumer`
- Producer branch reviewed: `feature/marbles-complete-generator`
- Producer HEAD at review: `a93f60f975eba3156b5b0aac20aa71203bec3ff5`
- Audio HEAD at review start: `8fe08bbd095e39ef726548c41ddf91a77fc5d4e0`
- Branches are diverged from merge base `5e15da076cbd2e12acdac81bd8c8bdefeb03ba0d`;
  producer is 24 commits ahead of the audio branch's base and audio is 42 commits
  ahead of producer. Do not merge them implicitly.

## Findings

### 1. New adapters are still planning helpers, not live producers

The producer branch now contains:

- `rings_seq_owner_transition.h` and `rings_seq_owner_transaction.h`
- `rings_arp_owner_state.h` and `rings_arp_owner_transaction.h`
- `marbles_rings_adapter.h` and `marbles_rings_trigger_bridge.h`

However, source inspection found no call sites for these adapter APIs in the
production paths:

- `seq.c` still stages physical keyboard events only. Its sequencer step path
  does not call `ric_rings_seq_owner_plan` or
  `ric_rings_seq_owner_stage_plan`.
- `seq.c` does not call the ARP owner-state adapter from `arp_fire`,
  `arp_chord`, `arp_off`, or `arp_silence`.
- `fx.c` does not consume the Marbles parameter or trigger adapters.
- `midi_control.c` continues to stage MIDI note groups and releases.

The helpers therefore improve the design and test surface, but they do not yet
populate all production transaction lanes.

### 2. Sequencer staging helper can partially append on capacity failure

`ric_rings_seq_owner_stage_plan()` validates each operation's fields first,
then pushes operations one by one into the sequencer lane. If a later push
fails because the lane fills, earlier operations remain appended. The helper
returns failure, but does not restore the original transaction.

The end-of-block transaction validator should fail closed if the lane overflow
flag is set; that prevents a partial transaction reaching a consumer, but it
also drops all events in the block and requests release-all. The helper's
"complete plan" comment should not be read as an atomic append guarantee.

Before live use, either preflight available lane capacity before the first push,
or stage into bounded scratch whose storage is not on the audio stack and
commit only after the complete plan validates.

### 3. ARP fire has the same two-group partial-append edge

`ric_rings_arp_owner_fire()` stages the old chord OFF and then the new chord
ON. It commits owner state only after both pushes, which is good, but if the
second push fails the first OFF remains in the transaction. The lane overflow
and final transaction validation should fail closed, but this is not an
atomic helper-level operation.

Add a capacity-exhaustion test where the OFF fits and the ON does not. Verify
the expected transaction poison/fail-closed behaviour, and preferably make
the pair append atomic without allocating a full transaction copy on the
interrupt stack.

### 4. Marbles trigger append is atomic but has a large stack cost

`marbles_rings_trigger_plan_append()` copies the complete
`ric_rings_event_transaction_t` to a local `pending` before staging and
validating. This gives rollback semantics, and the existing test verifies a
full strum lane is unchanged after failure. But the transaction is up to
approximately 4.4 KB, so this local copy is an unacceptable unmeasured stack
addition if called from a real-time audio/interrupt path.

Keep this helper out of the audio interrupt until the stack cost is removed or
measured against a documented safe stack budget. Prefer a bounded preflight
check for the at-most-two strum events, or persistent scratch with explicit
single-writer ownership.

### 5. The DSP consumer remains a separate blocker

Even after producers are wired, the current pinned Rings Part API cannot
represent arbitrary sample-offset T1/T2 events or same-sample multi-pitch
owner groups. The trigger planner correctly marks nonzero offsets and
multiple trigger sources as requiring an offset-aware Part API. Do not
translate those cases into the legacy block boolean and lose timing/identity.

The CPU1 consumer must remain disconnected until:
- keyboard, MIDI, sequencer, ARP and Marbles producers are wired and tested;
- every producer's failure path is bounded and fail-closed;
- the DSP Part refactor consumes owner-aware note groups and offset-aware strums;
- voice-local excitation, pitch state, sympathetic isolation and natural tails
  are tested;
- CPU2 exclusion and the existing stereo mixer contract remain intact.

## Test coverage observed

- Sequencer owner transition tests cover note, slide, tie, ratchet and release
  planning/state changes, but not transaction-lane capacity exhaustion.
- ARP owner tests cover saved chord snapshots, retrigger, replacement and
  release, but not the OFF-fits/ON-fails capacity case.
- Marbles trigger bridge tests cover offset preservation, simultaneous T1/T2,
  invalid offsets, and atomic rejection when the strum lane is full.

No CI run was started: this review changed no producer code and no production
audio code.


## Addendum: producer branch recheck

Date: 2026-12-18

A follow-up read-only check was made after the producer branch advanced to
`484a305e9da2b5ab66f3d31491f3f55d57496a31` (31 commits beyond the previously
reviewed `a93f60f975eba3156b5b0aac20aa71203bec3ff5`). The audio branch was not
rebased or merged.

The newer `seq.c` does contain event-transaction staging, but the inspected
call sites still stage physical keyboard groups only. It contains no calls to
`ric_rings_seq_owner_plan()` or
`ric_rings_seq_owner_stage_plan()`. The sequencer-owner transaction helper
therefore remains unwired to the live sequencer step path.

The rechecked `fx.c` contains no references to
`marbles_rings_adapter`, `marbles_rings_trigger_bridge`, or the event
transaction. The Marbles producer lane is still not connected there.

The rechecked `midi_control.c` contains event-transaction references, but no
sequencer/ARP owner adapter calls. The ARP owner-state adapter is therefore
still not wired by this file.

This confirms the original integration blocker remains. These observations are
read-only; no producer-owned source was edited. The producer branch remains
31 commits ahead of the previously reviewed point, so the earlier helper
atomicity and stack-cost findings should be revalidated against any later
changes before integration.


## Addendum: helper failure-path revalidation

The current producer HEAD was rechecked at
`484a305e9da2b5ab66f3d31491f3f55d57496a31`.

The earlier helper-level concerns remain present in the current headers:

- `ric_rings_seq_owner_stage_plan()` still appends each operation separately
  and has no preflight of remaining sequencer-lane capacity. A later push can
  fail after earlier operations were appended.
- `ric_rings_arp_owner_fire()` still appends the previous owner's OFF before
  appending the replacement owner's ON. It commits the owner state only after
  both, but the transaction lane can contain the first append if the second
  fails.
- `marbles_rings_trigger_plan_append()` still copies the entire
  `ric_rings_event_transaction_t` into the local variable `pending` before
  staging. This preserves rollback but retains the large automatic stack
  object; it must not be called from an interrupt path without a measured
  stack budget or a redesign.

The current tests still do not cover the sequencer lane case where an earlier
operation fits and a later one exhausts capacity, nor the ARP replacement case
where OFF fits but ON cannot be appended. The Marbles test does cover full
strum-lane rejection without modifying the original lane, but it does not
measure the helper's stack use.

No source or test changes were made on the producer branch. These are
integration-readiness findings, not a request to merge or alter producer-owned
work from this branch.
