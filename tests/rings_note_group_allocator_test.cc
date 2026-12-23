// SPDX-License-Identifier: GPL-3.0-only
// Host-only tests for atomic Rings note-group allocation; no DSP integration.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "firmware/src/rings_note_group_allocator.h"

namespace {
using namespace ric::rings_event;

void Require(bool condition, const char* message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

ric_rings_note_group_t Group(uint8_t kind, uint8_t source, uint16_t owner,
                             uint8_t a, uint8_t b = 0, uint8_t count = 1) {
  ric_rings_note_group_t group = {};
  group.sample_offset = 0;
  group.owner_id = owner;
  group.kind = kind;
  group.source = source;
  group.note_count = count;
  group.velocity = kind == RIC_RINGS_NOTE_OFF ? 0u : 100u;
  group.notes[0] = a;
  group.notes[1] = b;
  return group;
}

void TestChordAllocatesAtomically() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 4), "init four-voice allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t chord =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 17, 48, 55, 2);
  Require(GroupAllocatorApplyGroup(&state, chord, 128u, &result),
          "two-note chord allocation rejected");
  Require(result.count == 2 && result.voices[0] == 0 &&
          result.voices[1] == 1, "chord was not allocated as one group");
  Require(state.voices[0].owned && state.voices[1].owned &&
          state.voices[0].note == 48 && state.voices[1].note == 55,
          "chord ownership or pitch assignment incorrect");

  // A DSP drain acknowledgement must never release a voice that still has
  // a logical owner, even when its tail flag is set.
  const GroupAllocatorState before_drain_ack = state;
  Require(!GroupAllocatorMarkTailDrained(&state, 0u),
          "owned chord voice accepted a tail-drained acknowledgement");
  Require(std::memcmp(&state, &before_drain_ack, sizeof(state)) == 0,
          "rejected drain acknowledgement changed owned voice state");
}

void TestInsufficientCapacityDoesNotPartiallyAllocate() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 2), "init two-voice allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t chord =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 9, 60, 64, 3);
  const GroupAllocatorState before = state;
  result.count = 77;
  Require(!GroupAllocatorApplyGroup(&state, chord, 128u, &result),
          "oversized chord unexpectedly allocated");
  Require(std::memcmp(&state, &before, sizeof(state)) == 0,
          "failed chord allocation partially changed voices");
  Require(result.count == 77, "failed allocation modified result");
}

void TestNoteOffPreservesTailUntilExplicitStealOrDrain() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 2), "init tail test allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t on =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 31, 50, 57, 2);
  const ric_rings_note_group_t off =
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 31, 50, 57, 2);
  Require(GroupAllocatorApplyGroup(&state, on, 128u, &result), "allocate tail test chord");
  Require(GroupAllocatorApplyGroup(&state, off, 128u, &result), "release tail test chord");
  Require(!state.voices[0].owned && !state.voices[1].owned,
          "NOTE_OFF did not release logical ownership");
  Require(state.voices[0].tail_active && state.voices[1].tail_active,
          "NOTE_OFF incorrectly cleared DSP tail state");

  // A new chord may use these lanes only by explicitly reporting the
  // deliberate oldest-lane steals. The DSP adapter must reset both lanes.
  const ric_rings_note_group_t next =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 32, 62, 69, 2);
  Require(GroupAllocatorApplyGroup(&state, next, 128u, &result),
          "full-polyphony chord did not use deliberate voice stealing");
  Require(result.count == 2u && result.stolen_count == 2u &&
          result.stolen_voices[0] == 0u && result.stolen_voices[1] == 1u,
          "tail-active lanes were reused without explicit steal reporting");
  Require(state.voices[0].owned && state.voices[1].owned &&
          state.voices[0].source == RIC_RINGS_NOTE_SOURCE_MIDI &&
          state.voices[1].source == RIC_RINGS_NOTE_SOURCE_MIDI,
          "stolen lanes were not reassigned to the new chord owner");

  // A drained lane is preferred and can be reused without a steal.
  GroupAllocatorState drained = {};
  Require(GroupAllocatorInit(&drained, 2), "init drained-lane allocator");
  Require(GroupAllocatorApplyGroup(&drained, on, 128u, &result),
          "allocate drained-lane test chord");
  Require(GroupAllocatorApplyGroup(&drained, off, 128u, &result),
          "release drained-lane test chord");
  Require(GroupAllocatorMarkTailDrained(&drained, 0u), "mark first tail drained");
  Require(GroupAllocatorMarkTailDrained(&drained, 1u), "mark second tail drained");
  Require(GroupAllocatorApplyGroup(&drained, next, 128u, &result),
          "allocator did not reuse fully drained voices");
  Require(result.stolen_count == 0u,
          "allocator reported a steal when drained lanes were available");
}

void TestOwnerAndSourceIsolationAndRetrigger() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 4), "init owner isolation allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t on =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 12, 44, 51, 2);
  Require(GroupAllocatorApplyGroup(&state, on, 128u, &result), "allocate MIDI owner");
  ric_rings_note_group_t wrong_source =
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 12, 44, 51, 2);
  const GroupAllocatorState before = state;
  Require(!GroupAllocatorApplyGroup(&state, wrong_source, 128u, &result),
          "different source released MIDI owner");
  Require(std::memcmp(&state, &before, sizeof(state)) == 0,
          "wrong-source release mutated allocator");

  ric_rings_note_group_t retrigger =
      Group(RIC_RINGS_NOTE_RETRIGGER, RIC_RINGS_NOTE_SOURCE_MIDI, 12, 44, 51, 2);
  Require(GroupAllocatorApplyGroup(&state, retrigger, 128u, &result),
          "matching owner retrigger rejected");
  Require(result.count == 2 && state.voices[0].owned && state.voices[1].owned,
          "retrigger lost group ownership");

  ric_rings_note_group_t partial_release =
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 12, 44);
  const GroupAllocatorState before_partial_release = state;
  Require(!GroupAllocatorApplyGroup(&state, partial_release, 128u, &result),
          "single-note release partially released a chord owner");
  Require(std::memcmp(&state, &before_partial_release, sizeof(state)) == 0,
          "partial owner release mutated allocator");

  ric_rings_note_group_t partial_retrigger =
      Group(RIC_RINGS_NOTE_RETRIGGER, RIC_RINGS_NOTE_SOURCE_MIDI, 12, 44);
  Require(!GroupAllocatorApplyGroup(&state, partial_retrigger, 128u, &result),
          "single-note retrigger partially addressed a chord owner");
  Require(std::memcmp(&state, &before_partial_release, sizeof(state)) == 0,
          "partial retrigger mutated allocator");

  ric_rings_note_group_t partial_off =
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 12, 44, 52, 2);
  const GroupAllocatorState before_partial = state;
  Require(!GroupAllocatorApplyGroup(&state, partial_off, 128u, &result),
          "partial/mismatched chord release accepted");
  Require(std::memcmp(&state, &before_partial, sizeof(state)) == 0,
          "partial chord release changed state");
}

void TestDifferentOwnersMayHoldSamePitch() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 2), "init unison-owner allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t first =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 201, 60);
  const ric_rings_note_group_t second =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 20, 60);
  Require(GroupAllocatorApplyGroup(&state, first, 128u, &result),
          "first unison owner allocation rejected");
  Require(GroupAllocatorApplyGroup(&state, second, 128u, &result),
          "different owner with same pitch was rejected");
  const ric_rings_note_group_t first_off =
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 201, 60);
  Require(GroupAllocatorApplyGroup(&state, first_off, 128u, &result),
          "first unison owner release rejected");
  Require(!state.voices[0].owned && state.voices[1].owned &&
          state.voices[1].owner_id == 20u &&
          state.voices[1].source == RIC_RINGS_NOTE_SOURCE_KEYBOARD &&
          state.voices[1].note == 60u,
          "releasing one unison owner affected the other owner");
}

void TestOwnerIdsAreScopedToSource() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 2), "init source-scoped owner allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t midi_on =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 77, 60);
  const ric_rings_note_group_t keyboard_on =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 20, 64);
  Require(GroupAllocatorApplyGroup(&state, midi_on, 128u, &result),
          "MIDI owner allocation rejected");
  Require(GroupAllocatorApplyGroup(&state, keyboard_on, 128u, &result),
          "same owner ID from another source was treated as duplicate");
  const ric_rings_note_group_t midi_off =
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 77, 60);
  Require(GroupAllocatorApplyGroup(&state, midi_off, 128u, &result),
          "source-scoped MIDI release rejected");
  Require(!state.voices[0].owned && state.voices[1].owned &&
          state.voices[1].source == RIC_RINGS_NOTE_SOURCE_KEYBOARD &&
          state.voices[1].owner_id == 20u && state.voices[1].note == 64u,
          "MIDI release affected the keyboard owner sharing its ID");
}

void TestReleaseAllPreservesTailState() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 4), "init release-all allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t on =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, 88, 67, 0, 1);
  Require(GroupAllocatorApplyGroup(&state, on, 128u, &result), "allocate release-all note");
  Require(GroupAllocatorReleaseAll(&state), "release all owners");
  Require(!state.voices[0].owned && state.voices[0].tail_active,
          "release-all cut a DSP tail or retained ownership");
  Require(!GroupAllocatorMarkTailDrained(&state, 4),
          "out-of-range voice accepted as drained");
  Require(GroupAllocatorMarkTailDrained(&state, 0),
          "explicit tail drain confirmation rejected");
}

void TestMidiBulkReleaseUsesChannelAndSourceNoteOwner() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 4), "init MIDI bulk-release allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t channel_zero_chord =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 62, 48, 55, 2);
  const ric_rings_note_group_t channel_one_same_note =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 190, 60);
  const ric_rings_note_group_t keyboard_unison =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 7, 48);
  Require(GroupAllocatorApplyGroup(&state, channel_zero_chord, 128u, &result),
          "allocate channel-zero expanded chord");
  Require(GroupAllocatorApplyGroup(&state, channel_one_same_note, 128u, &result),
          "allocate channel-one MIDI owner");
  Require(GroupAllocatorApplyGroup(&state, keyboard_unison, 128u, &result),
          "allocate keyboard unison");

  uint8_t mask[RIC_RINGS_MIDI_OWNER_MASK_BYTES] = {};
  Require(ric_rings_midi_owner_mask_set(mask, 61u),
          "set source-note bit in MIDI bulk mask");
  ric_rings_midi_bulk_release_t release = {};
  Require(ric_rings_midi_bulk_release_build(&release, 128u, 12u, 0u, mask),
          "build channel-zero MIDI bulk release");
  Require(GroupAllocatorReleaseMidiMask(&state, release, 128u),
          "apply channel-zero MIDI bulk release");

  Require(!state.voices[0].owned && !state.voices[1].owned,
          "bulk release did not release every tone of expanded chord owner");
  Require(state.voices[0].tail_active && state.voices[1].tail_active,
          "bulk release incorrectly cleared audible chord tails");
  Require(state.voices[2].owned &&
          state.voices[2].owner_id == 190u &&
          state.voices[2].source == RIC_RINGS_NOTE_SOURCE_MIDI &&
          state.voices[2].note == 60u,
          "bulk release crossed MIDI channel boundary");
  Require(state.voices[3].owned &&
          state.voices[3].source == RIC_RINGS_NOTE_SOURCE_KEYBOARD,
          "bulk release affected a non-MIDI owner");

  const GroupAllocatorState before_invalid = state;
  release.channel = 16u;
  Require(!GroupAllocatorReleaseMidiMask(&state, release, 128u),
          "invalid MIDI channel accepted by bulk release");
  Require(std::memcmp(&state, &before_invalid, sizeof(state)) == 0,
          "invalid MIDI bulk release changed allocator state");
}

void TestMidiBulkReleaseSupportsMultipleSourceNotes() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 4), "init multi-note MIDI mask allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t first =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 62, 48);
  const ric_rings_note_group_t second =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 63, 52);
  const ric_rings_note_group_t other_channel =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 190, 60);
  const ric_rings_note_group_t keyboard =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 8, 64);
  Require(GroupAllocatorApplyGroup(&state, first, 128u, &result),
          "allocate first selected MIDI source note");
  Require(GroupAllocatorApplyGroup(&state, second, 128u, &result),
          "allocate second selected MIDI source note");
  Require(GroupAllocatorApplyGroup(&state, other_channel, 128u, &result),
          "allocate same source note on another channel");
  Require(GroupAllocatorApplyGroup(&state, keyboard, 128u, &result),
          "allocate keyboard owner beside MIDI owners");

  uint8_t mask[RIC_RINGS_MIDI_OWNER_MASK_BYTES] = {};
  Require(ric_rings_midi_owner_mask_set(mask, 61u), "set first MIDI source-note bit");
  Require(ric_rings_midi_owner_mask_set(mask, 62u), "set second MIDI source-note bit");
  ric_rings_midi_bulk_release_t release = {};
  Require(ric_rings_midi_bulk_release_build(&release, 128u, 13u, 0u, mask),
          "build multi-note channel-zero MIDI release");
  Require(GroupAllocatorReleaseMidiMask(&state, release, 128u),
          "apply multi-note channel-zero MIDI release");

  Require(!state.voices[0].owned && !state.voices[1].owned,
          "multi-note mask did not release both selected source-note owners");
  Require(state.voices[0].tail_active && state.voices[1].tail_active,
          "multi-note mask cleared selected DSP tails");
  Require(state.voices[2].owned && state.voices[2].owner_id == 190u &&
          state.voices[2].source == RIC_RINGS_NOTE_SOURCE_MIDI,
          "multi-note mask crossed MIDI channel boundary");
  Require(state.voices[3].owned &&
          state.voices[3].source == RIC_RINGS_NOTE_SOURCE_KEYBOARD,
          "multi-note mask affected keyboard ownership");
}

void TestSampleOffsetUsesActualBlockLength() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 2), "init block-boundary allocator");
  GroupAllocation result = {};
  ric_rings_note_group_t event =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 71, 60);
  event.sample_offset = 127u;
  Require(GroupAllocatorApplyGroup(&state, event, 128u, &result),
          "last valid sample offset rejected");
  Require(GroupAllocatorReleaseAll(&state), "release block-boundary owner");
  Require(GroupAllocatorMarkTailDrained(&state, 0u), "drain block-boundary tail");

  event.owner_id = 72u;
  event.sample_offset = 128u;
  const GroupAllocatorState before = state;
  result.count = 91u;
  Require(!GroupAllocatorApplyGroup(&state, event, 128u, &result),
          "offset equal to block length accepted");
  Require(std::memcmp(&state, &before, sizeof(state)) == 0,
          "invalid block offset mutated allocator");
  Require(result.count == 91u, "invalid block offset modified result");
  Require(!GroupAllocatorApplyGroup(&state, event, 0u, &result),
          "zero-length audio block accepted");
}

void TestMalformedGroupsRejectedAtomically() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 4), "init malformed-group allocator");
  GroupAllocation result = {};
  result.count = 61u;
  ric_rings_note_group_t group =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 102, 60, 60, 2);
  const GroupAllocatorState before = state;
  Require(!GroupAllocatorApplyGroup(&state, group, 128u, &result),
          "duplicate pitch in chord accepted");
  Require(std::memcmp(&state, &before, sizeof(state)) == 0,
          "duplicate-pitch rejection changed allocator state");
  Require(result.count == 61u, "duplicate-pitch rejection changed result");

  group = Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 102, 60);
  group.velocity = 0u;
  Require(!GroupAllocatorApplyGroup(&state, group, 128u, &result),
          "zero-velocity NOTE_ON accepted");

  group = Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 102, 60);
  group.velocity = 1u;
  Require(!GroupAllocatorApplyGroup(&state, group, 128u, &result),
          "nonzero-velocity NOTE_OFF accepted");

  group = Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 102, 60);
  group.source = 0u;
  Require(!GroupAllocatorApplyGroup(&state, group, 128u, &result),
          "invalid note source accepted");

  group = Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 102, 60);
  group.kind = 99u;
  Require(!GroupAllocatorApplyGroup(&state, group, 128u, &result),
          "unknown note-group kind accepted");
  Require(std::memcmp(&state, &before, sizeof(state)) == 0,
          "malformed group rejection changed allocator state");
}

void TestMalformedVoiceStateFailsClosed() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 2), "init malformed-state allocator");
  GroupAllocation result = {};
  result.count = 73u;
  const ric_rings_note_group_t on =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 101, 60);

  state.voices[0].owned = 2u;
  GroupAllocatorState before = state;
  Require(!GroupAllocatorApplyGroup(&state, on, 128u, &result),
          "non-boolean ownership state accepted");
  Require(std::memcmp(&state, &before, sizeof(state)) == 0,
          "invalid ownership state was modified");
  Require(result.count == 73u, "invalid ownership state modified result");

  Require(GroupAllocatorInit(&state, 2), "reinit malformed-state allocator");
  state.voices[0].owned = 1u;
  state.voices[0].owner_id = 101u;
  state.voices[0].source = RIC_RINGS_NOTE_SOURCE_MIDI;
  state.voices[0].note = 60u;
  state.voices[0].tail_active = 0u;
  before = state;
  Require(!GroupAllocatorMarkTailDrained(&state, 0u),
          "owned voice without active tail accepted as valid");
  Require(std::memcmp(&state, &before, sizeof(state)) == 0,
          "invalid owned voice changed during drain acknowledgement");

  Require(GroupAllocatorInit(&state, 2), "reinit tail-state allocator");
  state.voices[0].tail_active = 2u;
  Require(!GroupAllocatorApplyGroup(&state, on, 128u, &result),
          "non-boolean tail state accepted");

  Require(GroupAllocatorInit(&state, 1), "init out-of-range voice allocator");
  state.voices[1].tail_active = 1u;
  Require(!GroupAllocatorApplyGroup(&state, on, 128u, &result),
          "tail state outside configured polyphony accepted");

  Require(GroupAllocatorInit(&state, 2), "init duplicate-owner-pitch allocator");
  state.voices[0] = {101u, RIC_RINGS_NOTE_SOURCE_MIDI, 60u, 1u, 1u, 1u};
  state.voices[1] = {101u, RIC_RINGS_NOTE_SOURCE_MIDI, 60u, 1u, 1u, 2u};
  before = state;
  Require(!GroupAllocatorApplyGroup(&state, on, 128u, &result),
          "duplicate pitch in saved owner state accepted");
  Require(std::memcmp(&state, &before, sizeof(state)) == 0,
          "duplicate owner-pitch state was modified");
}

void TestPhysicalOwnerIdDomainsFailClosed() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 2), "init physical owner-domain allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t midi =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 2048u, 60u);
  const ric_rings_note_group_t keyboard =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 28u, 60u);
  Require(GroupAllocatorApplyGroup(&state, midi, 128u, &result),
          "MIDI upper valid owner ID rejected");
  Require(GroupAllocatorReleaseAll(&state), "release valid MIDI boundary owner");
  Require(GroupAllocatorMarkTailDrained(&state, 0u), "drain valid MIDI boundary owner");
  const GroupAllocatorState before_midi = state;
  Require(!GroupAllocatorApplyGroup(&state, Group(RIC_RINGS_NOTE_ON,
          RIC_RINGS_NOTE_SOURCE_MIDI, 2049u, 60u), 128u, &result),
          "out-of-domain MIDI owner ID accepted");
  Require(std::memcmp(&state, &before_midi, sizeof(state)) == 0,
          "invalid MIDI owner ID changed allocator state");

  Require(GroupAllocatorApplyGroup(&state, Group(RIC_RINGS_NOTE_ON,
          RIC_RINGS_NOTE_SOURCE_KEYBOARD, 27u, 60u), 128u, &result),
          "keyboard upper valid owner ID rejected");
  const GroupAllocatorState before_keyboard = state;
  Require(!GroupAllocatorApplyGroup(&state, keyboard, 128u, &result),
          "out-of-domain keyboard owner ID accepted");
  Require(std::memcmp(&state, &before_keyboard, sizeof(state)) == 0,
          "invalid keyboard owner ID changed allocator state");
}

void TestUnownedTailMustRetainAgeToBeStealable() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 1), "init tail-age invariant allocator");
  GroupAllocation result = {};
  Require(GroupAllocatorApplyGroup(&state,
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 1u, 60u),
      128u, &result), "allocate initial tail-age owner");
  Require(GroupAllocatorApplyGroup(&state,
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 1u, 60u),
      128u, &result), "release initial tail-age owner");
  Require(!state.voices[0].owned && state.voices[0].tail_active &&
          state.voices[0].age != 0u, "released tail lost its allocation age");

  GroupAllocatorState malformed = state;
  malformed.voices[0].age = 0u;
  Require(!GroupAllocatorValid(malformed),
          "unowned ringing tail without preserved age was accepted");
  const GroupAllocatorState before = malformed;
  const ric_rings_note_group_t next =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 2u, 72u);
  Require(!GroupAllocatorApplyGroup(&malformed, next, 128u, &result),
          "allocator stole a tail without a valid age");
  Require(std::memcmp(&malformed, &before, sizeof(malformed)) == 0,
          "invalid tail age changed allocator state");
}

void TestFullPolyphonyExplicitlyStealsOldestLane() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 4), "init oldest-steal allocator");
  GroupAllocation result = {};
  for (uint16_t owner = 1u; owner <= 4u; ++owner) {
    const ric_rings_note_group_t on =
        Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, owner,
              static_cast<uint8_t>(59u + owner));
    Require(GroupAllocatorApplyGroup(&state, on, 128u, &result),
            "fill one of four voice lanes");
    Require(result.stolen_count == 0u,
            "allocator reported a steal while a free lane existed");
  }

  // NOTE_OFF leaves the oldest resonator tail active. It remains eligible
  // for deliberate stealing only after every drained lane is exhausted.
  const ric_rings_note_group_t oldest_off =
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 1u, 60u);
  Require(GroupAllocatorApplyGroup(&state, oldest_off, 128u, &result),
          "release oldest owner's logical ownership");
  Require(!state.voices[0].owned && state.voices[0].tail_active,
          "oldest NOTE_OFF did not preserve its resonator tail");

  // A retrigger refreshes recency, so lane 0 remains the oldest.
  const ric_rings_note_group_t retrigger =
      Group(RIC_RINGS_NOTE_RETRIGGER, RIC_RINGS_NOTE_SOURCE_MIDI, 3u, 62u);
  Require(GroupAllocatorApplyGroup(&state, retrigger, 128u, &result),
          "refresh lane recency with retrigger");
  const ric_rings_note_group_t fifth =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 9u, 72u);
  Require(GroupAllocatorApplyGroup(&state, fifth, 128u, &result),
          "fifth note did not deliberately steal a lane");
  Require(result.count == 1u && result.stolen_count == 1u &&
          result.stolen_voices[0] == 0u && result.voices[0] == 0u,
          "oldest lane was not explicitly reported as stolen");
  Require(state.voices[0].owned &&
          state.voices[0].source == RIC_RINGS_NOTE_SOURCE_KEYBOARD &&
          state.voices[0].owner_id == 9u && state.voices[0].note == 72u,
          "stolen lane was not reassigned to the new owner");
  Require(state.voices[0].tail_active,
          "newly assigned lane did not enter active DSP state");
  Require(state.voices[1].owner_id == 2u &&
          state.voices[2].owner_id == 3u &&
          state.voices[3].owner_id == 4u,
          "steal disturbed a newer voice owner");
}

void TestThreeVoicePolyphonyMatchesUpstreamRange() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 3), "init three-voice allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t triad =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 301, 48, 55, 3);
  // Fill the third pitch explicitly; Group() initializes only its first two.
  ric_rings_note_group_t chord = triad;
  chord.notes[2] = 64u;
  Require(GroupAllocatorApplyGroup(&state, chord, 128u, &result),
          "three-note chord rejected at polyphony three");
  Require(result.count == 3u && result.voices[0] == 0u &&
          result.voices[1] == 1u && result.voices[2] == 2u,
          "three-note chord did not occupy three voices");
  ric_rings_note_group_t release =
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 301, 48, 55, 3);
  release.notes[2] = 64u;
  Require(GroupAllocatorApplyGroup(&state, release, 128u, &result),
          "release three-note chord before tail steal");
  const ric_rings_note_group_t extra =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 21, 72);
  Require(GroupAllocatorApplyGroup(&state, extra, 128u, &result),
          "three-voice allocator failed to steal a released ringing tail");
  Require(result.count == 1u && result.stolen_count == 1u &&
          result.stolen_voices[0] == 0u && result.voices[0] == 0u,
          "three-voice allocator did not explicitly report its oldest released-tail steal");
  Require(state.voices[0].owned &&
          state.voices[0].source == RIC_RINGS_NOTE_SOURCE_KEYBOARD &&
          state.voices[0].owner_id == 21u && state.voices[0].note == 72u &&
          !state.voices[1].owned && !state.voices[2].owned &&
          state.voices[1].tail_active && state.voices[2].tail_active,
          "three-voice steal reassigned the wrong lane or disturbed released tails");
  Require(GroupAllocatorInit(&state, 4), "init four-voice maximum");
}

void TestHeldOwnersCannotBeStolen() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 4), "init held-owner exclusion allocator");
  GroupAllocation result = {};
  for (uint16_t owner = 1u; owner <= 4u; ++owner) {
    Require(GroupAllocatorApplyGroup(&state,
        Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, owner,
              static_cast<uint8_t>(59u + owner)), 128u, &result),
        "allocate held owner in full polyphony");
  }
  const ric_rings_note_group_t fifth =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 27u, 72u);
  const GroupAllocatorState before = state;
  result.count = 91u;
  Require(!GroupAllocatorApplyGroup(&state, fifth, 128u, &result),
          "allocator stole a lane whose logical owner was still held");
  Require(std::memcmp(&state, &before, sizeof(state)) == 0,
          "rejected held-owner steal changed allocator state");
  Require(result.count == 91u,
          "rejected held-owner steal modified allocation result");

  const ric_rings_note_group_t release_oldest =
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 1u, 60u);
  Require(GroupAllocatorApplyGroup(&state, release_oldest, 128u, &result),
          "release oldest owner to make its tail eligible");
  Require(GroupAllocatorApplyGroup(&state, fifth, 128u, &result),
          "released ringing tail was not eligible for explicit steal");
  Require(result.count == 1u && result.stolen_count == 1u &&
          result.stolen_voices[0] == 0u && result.voices[0] == 0u,
          "released-tail steal did not select only the released oldest lane");
  for (size_t i = 1u; i < 4u; ++i) {
    Require(state.voices[i].owned && state.voices[i].owner_id == i + 1u,
            "released-tail steal disturbed a still-held owner");
  }
}

void TestInvalidStateAndPolyphony() {
  GroupAllocatorState state = {};
  Require(!GroupAllocatorInit(&state, 0), "zero polyphony accepted");
  Require(!GroupAllocatorInit(&state, 5), "polyphony above upstream maximum accepted");
  Require(GroupAllocatorInit(&state, 1), "init mono allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t chord =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 3, 60, 64, 2);
  Require(!GroupAllocatorApplyGroup(&state, chord, 128u, &result),
          "mono allocator accepted two-note chord");
}

}  // namespace

int main() {
  TestChordAllocatesAtomically();
  TestInsufficientCapacityDoesNotPartiallyAllocate();
  TestNoteOffPreservesTailUntilExplicitStealOrDrain();
  TestOwnerAndSourceIsolationAndRetrigger();
  TestDifferentOwnersMayHoldSamePitch();
  TestOwnerIdsAreScopedToSource();
  TestReleaseAllPreservesTailState();
  TestMidiBulkReleaseUsesChannelAndSourceNoteOwner();
  TestMidiBulkReleaseSupportsMultipleSourceNotes();
  TestUnownedTailMustRetainAgeToBeStealable();
  TestFullPolyphonyExplicitlyStealsOldestLane();
  TestThreeVoicePolyphonyMatchesUpstreamRange();
  TestHeldOwnersCannotBeStolen();
  TestInvalidStateAndPolyphony();
  TestPhysicalOwnerIdDomainsFailClosed();
  TestMalformedGroupsRejectedAtomically();
  TestMalformedVoiceStateFailsClosed();
  TestSampleOffsetUsesActualBlockLength();
  std::puts("Rings note-group allocator tests passed");
  return 0;
}
