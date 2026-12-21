// SPDX-License-Identifier: GPL-3.0-only
// Host tests for transaction-to-voice-command consumption.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "firmware/src/rings_event_consumer.h"

namespace {
using namespace ric::rings_event;
void Require(bool ok, const char* message) {
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
ric_rings_note_group_t Group(uint8_t kind, uint16_t owner,
                             uint8_t a, uint8_t b) {
  ric_rings_note_group_t g = {};
  g.sample_offset = kind == RIC_RINGS_NOTE_ON ? 4u : 20u;
  g.owner_id = owner;
  g.kind = kind;
  g.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
  g.note_count = 2u;
  g.velocity = kind == RIC_RINGS_NOTE_OFF ? 0u : 100u;
  g.notes[0] = a; g.notes[1] = b;
  return g;
}
void TestOrderedChordStrumAndRelease() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  ric_rings_note_group_t on = Group(RIC_RINGS_NOTE_ON, 41u, 60u, 64u);
  ric_rings_note_group_t off = Group(RIC_RINGS_NOTE_OFF, 41u, 60u, 64u);
  Require(ric_rings_event_push_sequencer(&tx, &on), "stage chord NOTE_ON");
  Require(ric_rings_event_push_sequencer(&tx, &off), "stage chord NOTE_OFF");
  Require(ric_rings_event_push_strum(&tx, 7u, RIC_RINGS_STRUM_T1),
          "stage strum between note events");
  Require(ric_rings_event_transaction_validate(&tx), "validate transaction");

  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u), "init allocator");
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  VoiceCommand commands[8] = {};
  size_t count = 0u;

  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume NOTE_ON");
  Require(count == 2u && commands[0].sample_offset == 4u &&
          commands[1].sample_offset == 4u &&
          commands[0].kind == kVoiceCommandNoteOn &&
          commands[1].kind == kVoiceCommandNoteOn &&
          commands[0].voice == 0u && commands[1].voice == 1u &&
          commands[0].note == 60u && commands[1].note == 64u,
          "chord did not become two ordered voice commands");
  Require(allocator.voices[0].owned && allocator.voices[1].owned,
          "NOTE_ON did not commit complete owner group");

  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume strum");
  Require(count == 3u && commands[2].kind == kVoiceCommandStrum &&
          commands[2].sample_offset == 7u &&
          commands[2].trigger_mask == RIC_RINGS_STRUM_T1,
          "strum lost its sample position or source mask");

  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume NOTE_OFF");
  Require(count == 5u && commands[3].kind == kVoiceCommandNoteOff &&
          commands[4].kind == kVoiceCommandNoteOff &&
          commands[3].sample_offset == 20u &&
          commands[3].voice == 0u && commands[4].voice == 1u,
          "NOTE_OFF did not release the complete chord");
  Require(!allocator.voices[0].owned && !allocator.voices[1].owned &&
          allocator.voices[0].tail_active && allocator.voices[1].tail_active,
          "NOTE_OFF failed to preserve DSP tail occupancy");
  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 0,
          "consumer did not stop at end of transaction");
}
void TestOutputCapacityFailureIsAtomic() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  ric_rings_note_group_t on = Group(RIC_RINGS_NOTE_ON, 42u, 48u, 55u);
  Require(ric_rings_event_push_sequencer(&tx, &on), "stage capacity chord");
  Require(ric_rings_event_transaction_validate(&tx), "validate capacity transaction");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u), "init capacity allocator");
  const GroupAllocatorState before_allocator = allocator;
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  const ric_rings_event_cursor_t before_cursor = cursor;
  VoiceCommand commands[1] = {};
  size_t count = 0u;
  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 1u, &count) == -1,
          "insufficient output capacity was accepted");
  Require(std::memcmp(&allocator, &before_allocator, sizeof(allocator)) == 0 &&
          std::memcmp(&cursor, &before_cursor, sizeof(cursor)) == 0 &&
          count == 0u,
          "capacity failure partially committed consumer state");
}
}
int main() {
  TestOrderedChordStrumAndRelease();
  TestOutputCapacityFailureIsAtomic();
  std::puts("Rings transaction-to-voice-command consumer tests: PASS");
  return 0;
}
