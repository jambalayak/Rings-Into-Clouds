// SPDX-License-Identifier: GPL-3.0-only
// Host tests for preflighted streaming Rings note-group timeline.
#include <cassert>
#include <cstdio>
#include <cstring>
#include "firmware/src/rings_note_group_timeline.h"

using namespace ric::rings_event;

static ric_rings_note_group_t Group(uint8_t kind, uint16_t owner,
                                    uint8_t a, uint8_t b) {
  ric_rings_note_group_t g = {};
  g.sample_offset = kind == RIC_RINGS_NOTE_ON ? 4u : 20u;
  g.owner_id = owner;
  g.kind = kind;
  g.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
  g.note_count = 2u;
  g.velocity = kind == RIC_RINGS_NOTE_OFF ? 0u : 100u;
  g.notes[0] = a;
  g.notes[1] = b;
  return g;
}

static void TestPreflightAndStreamingOrder() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  const ric_rings_note_group_t on = Group(RIC_RINGS_NOTE_ON, 41u, 60u, 64u);
  const ric_rings_note_group_t off = Group(RIC_RINGS_NOTE_OFF, 41u, 60u, 64u);
  assert(ric_rings_event_push_sequencer(&tx, &on));
  assert(ric_rings_event_push_strum(&tx, 7u, RIC_RINGS_STRUM_T1));
  assert(ric_rings_event_push_sequencer(&tx, &off));
  assert(ric_rings_event_transaction_validate(&tx));

  GroupAllocatorState initial = {};
  assert(GroupAllocatorInit(&initial, 4u));
  const GroupAllocatorState initial_copy = initial;
  NoteGroupTimeline timeline = {};
  assert(NoteGroupTimelineBegin(&timeline, &tx, &initial));
  assert(timeline.preflight_actions == 3u);
  assert(std::memcmp(&initial, &initial_copy, sizeof(initial)) == 0);

  VoiceCommand commands[RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {};
  size_t count = 0u;
  assert(NoteGroupTimelineNext(&timeline, commands, 4u, &count) == 1);
  assert(count == 2u && commands[0].kind == kVoiceCommandNoteOn &&
         commands[1].kind == kVoiceCommandNoteOn);
  assert(commands[0].sample_offset == 4u &&
         commands[1].sample_offset == 4u);
  assert(commands[0].voice == 0u && commands[1].voice == 1u);
  assert(commands[0].note == 60u && commands[1].note == 64u);

  assert(NoteGroupTimelineNext(&timeline, commands, 4u, &count) == 1);
  assert(count == 1u && commands[0].kind == kVoiceCommandStrum &&
         commands[0].sample_offset == 7u &&
         commands[0].trigger_mask == RIC_RINGS_STRUM_T1);

  assert(NoteGroupTimelineNext(&timeline, commands, 4u, &count) == 1);
  assert(count == 2u && commands[0].kind == kVoiceCommandNoteOff &&
         commands[1].kind == kVoiceCommandNoteOff);
  assert(commands[0].sample_offset == 20u &&
         commands[1].sample_offset == 20u);
  assert(!timeline.allocator.voices[0].owned &&
         !timeline.allocator.voices[1].owned);
  assert(timeline.allocator.voices[0].tail_active &&
         timeline.allocator.voices[1].tail_active);

  assert(NoteGroupTimelineNext(&timeline, commands, 4u, &count) == 0);
  assert(timeline.finished && count == 0u);
  assert(NoteGroupTimelineNext(&timeline, commands, 4u, &count) == -1);
  // The DSP can report a quiet tail after the event cursor reaches block end.
  assert(NoteGroupTimelineMarkTailDrained(&timeline, 0u));
  assert(NoteGroupTimelineMarkTailDrained(&timeline, 1u));
  assert(!timeline.allocator.voices[0].tail_active &&
         !timeline.allocator.voices[1].tail_active);
}

static void TestPreflightRejectsBeforeTimelineMutation() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  const ric_rings_note_group_t on = Group(RIC_RINGS_NOTE_ON, 42u, 48u, 55u);
  assert(ric_rings_event_push_sequencer(&tx, &on));
  assert(ric_rings_event_transaction_validate(&tx));

  GroupAllocatorState full = {};
  assert(GroupAllocatorInit(&full, 4u));
  GroupAllocation allocation = {};
  ric_rings_note_group_t held = {};
  held.sample_offset = 0u;
  held.owner_id = 100u;
  held.kind = RIC_RINGS_NOTE_ON;
  held.source = RIC_RINGS_NOTE_SOURCE_MIDI;
  held.note_count = 4u;
  held.velocity = 100u;
  held.notes[0] = 40u; held.notes[1] = 44u;
  held.notes[2] = 47u; held.notes[3] = 52u;
  assert(GroupAllocatorApplyGroup(&full, held, 32u, &allocation));
  const GroupAllocatorState before = full;

  NoteGroupTimeline timeline = {};
  timeline.preflight_valid = 0x5au;
  assert(!NoteGroupTimelineBegin(&timeline, &tx, &full));
  assert(timeline.preflight_valid == 0x5au);
  assert(std::memcmp(&full, &before, sizeof(full)) == 0);
}

static void TestUnvalidatedAndBadArgumentsFailClosed() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  GroupAllocatorState allocator = {};
  assert(GroupAllocatorInit(&allocator, 2u));
  NoteGroupTimeline timeline = {};
  assert(!NoteGroupTimelineBegin(&timeline, &tx, &allocator));
  assert(!NoteGroupTimelineBegin(nullptr, &tx, &allocator));
  assert(!NoteGroupTimelineBegin(&timeline, &tx, nullptr));
  assert(!NoteGroupTimelineBegin(&timeline, nullptr, &allocator));
}

int main() {
  TestPreflightAndStreamingOrder();
  TestPreflightRejectsBeforeTimelineMutation();
  TestUnvalidatedAndBadArgumentsFailClosed();
  std::puts("Rings note-group timeline tests: PASS");
  return 0;
}
