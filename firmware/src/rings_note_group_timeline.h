// SPDX-License-Identifier: GPL-3.0-only
// Preflighted, allocation-aware cursor for the Rings audio consumer.
// This keeps the validated transaction streaming; it never copies the event lanes.
#ifndef RIC_RINGS_NOTE_GROUP_TIMELINE_H_
#define RIC_RINGS_NOTE_GROUP_TIMELINE_H_

#include <stddef.h>
#include <stdint.h>
#include "rings_event_consumer.h"

namespace ric {
namespace rings_event {

struct NoteGroupTimeline {
  const ric_rings_event_transaction_t* transaction;
  ric_rings_event_cursor_t cursor;
  GroupAllocatorState allocator;
  uint16_t block_samples;
  uint16_t preflight_actions;
  uint16_t consumed_actions;
  uint8_t preflight_valid;
  uint8_t finished;
};

// Validate the complete ordered transaction against a private allocator
// snapshot before any DSP or rate-converter state is advanced. Each action
// emits at most four voice commands, so scratch remains constant-size.
inline bool NoteGroupTimelineBegin(
    NoteGroupTimeline* timeline,
    const ric_rings_event_transaction_t* transaction,
    const GroupAllocatorState* initial_allocator) {
  if (!timeline || !transaction || !initial_allocator ||
      !transaction->validated || transaction->failed_closed ||
      !transaction->midi.block_samples ||
      !GroupAllocatorValid(*initial_allocator)) return false;

  GroupAllocatorState simulated = *initial_allocator;
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(transaction, &cursor);
  VoiceCommand commands[RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {};
  uint16_t actions = 0u;

  for (;;) {
    size_t command_count = 0u;
    const int result = ConsumeNextAction(
        *transaction, &cursor, &simulated, commands,
        RIC_RINGS_NOTE_GROUP_MAX_NOTES, &command_count);
    if (result < 0 || command_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES)
      return false;
    if (result == 0) break;
    if (actions == UINT16_MAX) return false;
    ++actions;
  }

  NoteGroupTimeline pending = {};
  pending.transaction = transaction;
  pending.allocator = *initial_allocator;
  pending.block_samples = transaction->midi.block_samples;
  pending.preflight_actions = actions;
  ric_rings_event_cursor_init(transaction, &pending.cursor);
  pending.preflight_valid = 1u;
  *timeline = pending;
  return true;
}

// Return one transaction action as up to four voice commands. Commands from a
// chord are returned together at one sample offset. The caller must apply all
// commands from that action before rendering the sample at that offset.
// Returns 1 for an action, 0 at end-of-block, and -1 on misuse/failure.
inline int NoteGroupTimelineNext(
    NoteGroupTimeline* timeline,
    VoiceCommand* commands,
    size_t command_capacity,
    size_t* command_count) {
  if (!timeline || !timeline->preflight_valid || timeline->finished ||
      !timeline->transaction || !command_count ||
      command_capacity < RIC_RINGS_NOTE_GROUP_MAX_NOTES || !commands)
    return -1;

  size_t count = 0u;
  const int result = ConsumeNextAction(
      *timeline->transaction, &timeline->cursor, &timeline->allocator,
      commands, command_capacity, &count);
  if (result < 0 || count > RIC_RINGS_NOTE_GROUP_MAX_NOTES)
    return -1;
  if (result == 0) {
    if (timeline->consumed_actions != timeline->preflight_actions)
      return -1;
    timeline->finished = 1u;
    *command_count = 0u;
    return 0;
  }

  if (timeline->consumed_actions >= timeline->preflight_actions ||
      (count && commands[0].sample_offset >= timeline->block_samples))
    return -1;
  for (size_t i = 1u; i < count; ++i) {
    if (commands[i].sample_offset != commands[0].sample_offset)
      return -1;
  }
  ++timeline->consumed_actions;
  *command_count = count;
  return 1;
}

// A DSP tail detector may release a slot only after its output is measured
// quiet. Logical NOTE_OFF never clears tail occupancy.
inline bool NoteGroupTimelineMarkTailDrained(
    NoteGroupTimeline* timeline, uint8_t voice_index) {
  return timeline && timeline->preflight_valid && !timeline->finished &&
      GroupAllocatorMarkTailDrained(&timeline->allocator, voice_index);
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_NOTE_GROUP_TIMELINE_H_
