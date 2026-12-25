// SPDX-License-Identifier: GPL-3.0-only
// Host-only tests for atomic Rings note-group allocation; no DSP integration.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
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

void TestNoteOffReleasesOwnerButKeepsTailBusy() {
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

  const ric_rings_note_group_t next =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 32, 62, 69, 2);
  Require(GroupAllocatorApplyGroup(&state, next, 128u, &result),
          "allocator did not explicitly steal when all lanes still had tails");
  Require(result.count == 2u && result.stolen_count == 2u &&
          result.stolen_voices[0] == 0u && result.stolen_voices[1] == 1u &&
          result.voices[0] == 0u && result.voices[1] == 1u,
          "oldest-tail chord steal was not explicit and lane-addressed");
  Require(state.voices[0].owned && state.voices[1].owned &&
          state.voices[0].owner_id == 32u && state.voices[1].owner_id == 32u,
          "stolen tails were not reassigned to the new owner");

  Require(GroupAllocatorReleaseAll(&state), "release replacement chord owners");
  Require(GroupAllocatorMarkTailDrained(&state, 0), "mark first tail drained");
  Require(GroupAllocatorMarkTailDrained(&state, 1), "mark second tail drained");
  Require(GroupAllocatorApplyGroup(&state, next, 128u, &result),
          "allocator did not reuse fully drained voices");
  Require(result.stolen_count == 0u,
          "drained-lane reuse was incorrectly marked as a steal");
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
  state.voices[0] = {101u, RIC_RINGS_NOTE_SOURCE_MIDI, 60u, 1u, 1u, 0u, 1u};
  state.voices[1] = {101u, RIC_RINGS_NOTE_SOURCE_MIDI, 60u, 1u, 1u, 0u, 2u};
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


void TestMeasuredTailDrainRequiresConsecutiveQuietBlocks() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 2), "init measured-tail allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t on =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 401, 48, 55, 2);
  const ric_rings_note_group_t off =
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 401, 48, 55, 2);
  Require(GroupAllocatorApplyGroup(&state, on, 128u, &result),
          "allocate measured-tail chord");
  Require(!GroupAllocatorObserveTail(&state, 0u, 0u, 4u, 3u),
          "held voice drained while note was owned");
  Require(state.voices[0].quiet_blocks == 0u,
          "held voice accumulated quiet blocks");
  Require(GroupAllocatorApplyGroup(&state, off, 128u, &result),
          "release measured-tail chord");

  Require(!GroupAllocatorObserveTail(&state, 0u, 5u, 4u, 3u),
          "loud tail block drained voice");
  Require(state.voices[0].quiet_blocks == 0u,
          "loud block did not reset quiet window");
  Require(!GroupAllocatorObserveTail(&state, 0u, 4u, 4u, 3u),
          "first quiet block drained voice");
  Require(state.voices[0].quiet_blocks == 1u,
          "first quiet block was not counted");
  Require(!GroupAllocatorObserveTail(&state, 0u, 0u, 4u, 3u),
          "second quiet block drained voice early");
  Require(GroupAllocatorObserveTail(&state, 0u, 3u, 4u, 3u),
          "third consecutive quiet block did not drain first voice");
  Require(!state.voices[0].tail_active &&
          state.voices[0].quiet_blocks == 0u,
          "drain completion did not clear first voice tail state");
  const ric_rings_note_group_t next =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 402, 60, 64, 2);
  Require(GroupAllocatorApplyGroup(&state, next, 128u, &result),
          "allocator did not prefer the measured-drained lane and steal the remaining tail");
  Require(result.count == 2u && result.stolen_count == 1u &&
          result.stolen_voices[0] == 1u &&
          result.voices[0] == 0u && result.voices[1] == 1u,
          "allocator failed drained-first allocation with one explicit oldest-tail steal");

  Require(GroupAllocatorReleaseAll(&state),
          "release measured-tail replacement owners");
  Require(GroupAllocatorObserveTail(&state, 0u, 0u, 4u, 3u) == false &&
          GroupAllocatorObserveTail(&state, 0u, 0u, 4u, 3u) == false &&
          GroupAllocatorObserveTail(&state, 0u, 0u, 4u, 3u),
          "reused first voice did not require three quiet blocks to drain");
  Require(!state.voices[0].tail_active &&
          state.voices[0].quiet_blocks == 0u,
          "drain completion did not clear first voice tail state");
  Require(GroupAllocatorObserveTail(&state, 1u, 0u, 4u, 3u) == false &&
          GroupAllocatorObserveTail(&state, 1u, 0u, 4u, 3u) == false &&
          GroupAllocatorObserveTail(&state, 1u, 0u, 4u, 3u),
          "stolen second voice did not require three quiet blocks to drain");
  Require(GroupAllocatorObserveTail(&state, 0u, 0u, 4u, 3u),
          "already drained voice was not reported free");
  Require(!GroupAllocatorObserveTail(&state, 0u, 0u, 4u, 0u),
          "zero quiet-window configuration accepted");
  Require(GroupAllocatorApplyGroup(&state, next, 128u, &result),
          "allocator did not reuse fully measured-drained chord slots");
  Require(result.stolen_count == 0u,
          "fully drained lanes were incorrectly reported as steals");
}

void TestFloatPeakAdapterFailsSafe() {
  GroupAllocatorState state = {};
  Require(GroupAllocatorInit(&state, 1), "init float-peak allocator");
  GroupAllocation result = {};
  Require(GroupAllocatorApplyGroup(&state,
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 501, 60),
      128u, &result), "allocate float-peak voice");
  Require(GroupAllocatorApplyGroup(&state,
      Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 501, 60),
      128u, &result), "release float-peak voice");

  Require(!GroupAllocatorObserveTailFloat(&state, 0u, 0.01f, 0.02f, 2u),
          "first quiet float block drained voice");
  Require(state.voices[0].quiet_blocks == 1u,
          "quiet float block was not counted");
  Require(!GroupAllocatorObserveTailFloat(
      &state, 0u, std::numeric_limits<float>::quiet_NaN(), 0.02f, 2u),
      "NaN measurement drained voice");
  Require(state.voices[0].quiet_blocks == 0u,
          "NaN measurement did not reset quiet window");
  Require(!GroupAllocatorObserveTailFloat(
      &state, 0u, std::numeric_limits<float>::infinity(), 0.02f, 2u),
      "infinite measurement drained voice");
  Require(!GroupAllocatorObserveTailFloat(&state, 0u, -0.01f, 0.02f, 2u),
          "negative measurement drained voice");
  Require(state.voices[0].quiet_blocks == 0u,
          "invalid measurements did not keep the tail protected");
  Require(!GroupAllocatorObserveTailFloat(&state, 0u, 0.02f, 0.02f, 2u),
          "threshold-equal first quiet block drained voice");
  Require(GroupAllocatorObserveTailFloat(&state, 0u, 0.019f, 0.02f, 2u),
          "second valid quiet float block did not drain voice");
}

void TestInvalidStateAndPolyphony() {
  GroupAllocatorState state = {};
  Require(!GroupAllocatorInit(&state, 3), "unsupported polyphony accepted");
  Require(GroupAllocatorInit(&state, 1), "init mono allocator");
  GroupAllocation result = {};
  const ric_rings_note_group_t chord =
      Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 3, 60, 64, 2);
  Require(!GroupAllocatorApplyGroup(&state, chord, 128u, &result),
          "mono allocator accepted two-note chord");
}

void TestRetuneSequencerOwnerWithoutAllocation() {
  GroupAllocatorState state = {};
  GroupAllocation result = {};
  Require(GroupAllocatorInit(&state, 4u), "pitch allocator init");
  const auto manual = Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 21u, 60u);
  const auto seq = Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 21u, 60u);
  const auto chord = Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
                           22u, 60u, 64u, 2u);
  Require(GroupAllocatorApplyGroup(&state, manual, 24u, &result) &&
          GroupAllocatorApplyGroup(&state, seq, 24u, &result) &&
          GroupAllocatorApplyGroup(&state, chord, 24u, &result),
          "pitch allocator owner setup failed");
  auto expected = state;
  expected.voices[1].note = 67u;
  Require(GroupAllocatorRetuneSequencerOwner(&state, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
              21u, 67u, &result), "valid pitch-only retune rejected");
  Require(result.count == 1u && result.voices[0] == 1u && !result.stolen_count,
          "pitch-only retune allocated or stole a lane");
  Require(std::memcmp(&state, &expected, sizeof(state)) == 0,
          "retune changed age, gate, tail, or another note");

  for (unsigned bad = 0; bad < 4u; ++bad) {
    uint8_t source = RIC_RINGS_NOTE_SOURCE_SEQUENCER, note = 70u;
    uint16_t owner = 21u;
    switch (bad) {
      case 0u: source = RIC_RINGS_NOTE_SOURCE_MIDI; break;
      case 1u: owner = 22u; break; // ambiguous chord
      case 2u: owner = 23u; break; // stale owner
      case 3u: note = 128u; break;
    }
    auto before_state = state;
    auto before_result = result;
    Require(!GroupAllocatorRetuneSequencerOwner(&state, source, owner, note, &result) &&
            std::memcmp(&state, &before_state, sizeof(state)) == 0 &&
            std::memcmp(&result, &before_result, sizeof(result)) == 0,
            "invalid pitch-only retune mutated state/result");
  }
  auto off = Group(RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 21u, 67u);
  Require(GroupAllocatorApplyGroup(&state, off, 24u, &result),
          "owner release did not use newly retuned pitch");
  const auto released = state;
  Require(!GroupAllocatorRetuneSequencerOwner(&state, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
              21u, 70u, &result) &&
          std::memcmp(&state, &released, sizeof(state)) == 0 &&
          state.voices[1].tail_active,
          "pitch-only retune targeted released tail");
}

void TestChordSlideCompletePitchSet() {
  // Exercise every nonempty old/destination subset of four pitches,
  // including overlap, reorder, disjoint sets, growth and shrink.
  for (unsigned old_mask = 1u; old_mask < 16u; ++old_mask) {
    for (unsigned next_mask = 1u; next_mask < 16u; ++next_mask) {
      GroupAllocatorState state = {};
      GroupAllocation ordinary = {};
      ChordSlideAllocation slide = {};
      Require(GroupAllocatorInit(&state, 4u), "slide init");
      auto on = Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 42u, 0u);
      on.note_count = 0u;
      uint8_t next_notes[4] = {}, next_count = 0u;
      for (unsigned j = 0; j < 4u; ++j) {
        if (old_mask & (1u << j)) on.notes[on.note_count++] = 60u + j;
        // Reverse the destination order to ensure common notes match by pitch.
        if (next_mask & (1u << (3u - j))) next_notes[next_count++] = 63u - j;
      }
      Require(GroupAllocatorApplyGroup(&state, on, 24u, &ordinary), "slide setup");
      const auto before = state;
      Require(GroupAllocatorSlideSequencerChord(&state, on.source, on.owner_id,
                  next_notes, next_count, &slide), "valid chord slide rejected");
      Require(slide.count <= 4u && GroupAllocatorValid(state), "invalid slide result");
      unsigned seen = 0u, touched_lanes = 0u;
      for (unsigned i = 0; i < state.polyphony; ++i) {
        const auto& voice = state.voices[i];
        if (voice.owned) {
          Require(voice.owner_id == 42u && voice.source == on.source &&
                  voice.note >= 60u && voice.note <= 63u,
                  "slide changed owner or pitch domain");
          seen |= 1u << (voice.note - 60u);
        }
        const auto& old = before.voices[i];
        if (old.owned && (next_mask & (1u << (old.note - 60u))))
          Require(std::memcmp(&old, &voice, sizeof(voice)) == 0,
                  "common chord pitch retriggered or moved lanes");
      }
      Require(seen == next_mask, "slide produced wrong destination chord");
      unsigned retunes = 0u, releases = 0u, onsets = 0u;
      for (unsigned j = 0; j < slide.count; ++j) {
        const auto& action = slide.actions[j];
        Require(action.voice < state.polyphony &&
                !(touched_lanes & (1u << action.voice)) &&
                !action.reset_before_note_on, "unexpected duplicate lane or reset");
        touched_lanes |= 1u << action.voice;
        const auto& old = before.voices[action.voice];
        const auto& now = state.voices[action.voice];
        if (action.kind == RIC_RINGS_NOTE_PITCH) {
          ++retunes;
          auto expected = old; expected.note = action.note;
          Require(old.owned && std::memcmp(&expected, &now, sizeof(now)) == 0,
                  "legato chord retune disturbed gate/age/tail");
        } else if (action.kind == RIC_RINGS_NOTE_OFF) {
          ++releases;
          Require(old.owned && !now.owned && now.tail_active &&
                  now.age == old.age && action.note == old.note,
                  "slide release cut tail or released wrong note");
        } else {
          ++onsets;
          Require(action.kind == RIC_RINGS_NOTE_ON && !old.tail_active &&
                  !old.owned && now.owned && now.note == action.note,
                  "slide expansion failed to allocate drained lane");
        }
      }
      unsigned removed = 0u, added = 0u;
      for (unsigned j = 0; j < 4u; ++j) {
        if ((old_mask & ~next_mask) & (1u << j)) ++removed;
        if ((next_mask & ~old_mask) & (1u << j)) ++added;
      }
      const unsigned paired = removed < added ? removed : added;
      Require(retunes == paired && releases == removed - paired &&
              onsets == added - paired, "nonminimal chord slide action count");
      auto off = on; off.kind = RIC_RINGS_NOTE_OFF; off.velocity = 0u;
      off.note_count = next_count;
      for (unsigned j = 0; j < next_count; ++j) off.notes[j] = next_notes[j];
      Require(GroupAllocatorApplyGroup(&state, off, 24u, &ordinary),
              "whole-owner release did not resolve destination pitches");
    }
  }
  std::puts("225 complete chord-slide pitch-set combinations passed");
}

void TestChordSlideTailAndAtomicRejection() {
  GroupAllocatorState state = {};
  GroupAllocation ordinary = {};
  ChordSlideAllocation slide = {};
  Require(GroupAllocatorInit(&state, 4u), "tail slide init");
  const auto manual = Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 42u, 36u);
  const auto seq = Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 42u, 60u);
  auto tail = Group(RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 3u, 48u, 49u, 2u);
  Require(GroupAllocatorApplyGroup(&state, manual, 24u, &ordinary) &&
          GroupAllocatorApplyGroup(&state, seq, 24u, &ordinary) &&
          GroupAllocatorApplyGroup(&state, tail, 24u, &ordinary), "tail slide setup");
  tail.kind = RIC_RINGS_NOTE_OFF; tail.velocity = 0u;
  Require(GroupAllocatorApplyGroup(&state, tail, 24u, &ordinary), "release two tails");
  const auto original_manual = state.voices[0];
  const uint8_t growth[] = {60u, 67u, 71u};
  Require(GroupAllocatorSlideSequencerChord(&state, seq.source, seq.owner_id,
              growth, 3u, &slide), "slide expansion into released tails failed");
  Require(slide.count == 2u && slide.actions[0].voice == 2u &&
          slide.actions[1].voice == 3u && slide.actions[0].reset_before_note_on &&
          slide.actions[1].reset_before_note_on &&
          slide.actions[0].kind == RIC_RINGS_NOTE_ON &&
          slide.actions[1].kind == RIC_RINGS_NOTE_ON,
          "tail expansion failed to mark oldest released lanes for explicit reset");
  Require(std::memcmp(&state.voices[0], &original_manual, sizeof(original_manual)) == 0,
          "slide disturbed colliding manual source/owner ID");
  const auto before = state;
  const auto prior_slide = slide;
  const uint8_t overfull[] = {60u, 64u, 67u, 71u};
  const uint8_t duplicate[] = {60u, 60u};
  const uint8_t invalid[] = {128u};
  Require(!GroupAllocatorSlideSequencerChord(&state, seq.source, seq.owner_id, overfull, 4u, &slide) &&
          !GroupAllocatorSlideSequencerChord(&state, seq.source, seq.owner_id, duplicate, 2u, &slide) &&
          !GroupAllocatorSlideSequencerChord(&state, seq.source, seq.owner_id, invalid, 1u, &slide) &&
          !GroupAllocatorSlideSequencerChord(&state, seq.source, 99u, growth, 3u, &slide) &&
          !GroupAllocatorSlideSequencerChord(&state, manual.source, manual.owner_id, growth, 3u, &slide) &&
          !GroupAllocatorSlideSequencerChord(&state, seq.source, seq.owner_id, growth, 0u, &slide) &&
          std::memcmp(&state, &before, sizeof(state)) == 0 &&
          std::memcmp(&slide, &prior_slide, sizeof(slide)) == 0,
          "invalid or over-capacity slide changed state/output");
}

}  // namespace

int main() {
  TestChordSlideCompletePitchSet();
  TestChordSlideTailAndAtomicRejection();
  TestRetuneSequencerOwnerWithoutAllocation();
  TestChordAllocatesAtomically();
  TestInsufficientCapacityDoesNotPartiallyAllocate();
  TestNoteOffReleasesOwnerButKeepsTailBusy();
  TestMeasuredTailDrainRequiresConsecutiveQuietBlocks();
  TestFloatPeakAdapterFailsSafe();
  TestOwnerAndSourceIsolationAndRetrigger();
  TestDifferentOwnersMayHoldSamePitch();
  TestOwnerIdsAreScopedToSource();
  TestReleaseAllPreservesTailState();
  TestMidiBulkReleaseUsesChannelAndSourceNoteOwner();
  TestMidiBulkReleaseSupportsMultipleSourceNotes();
  TestInvalidStateAndPolyphony();
  TestPhysicalOwnerIdDomainsFailClosed();
  TestMalformedGroupsRejectedAtomically();
  TestMalformedVoiceStateFailsClosed();
  TestSampleOffsetUsesActualBlockLength();
  std::puts("Rings note-group allocator tests passed");
  return 0;
}
