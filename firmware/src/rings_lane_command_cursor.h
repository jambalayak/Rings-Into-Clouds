// SPDX-License-Identifier: GPL-3.0-only
// Bounded sample cursor over the stable merged Rings lane command stream.
#ifndef RIC_RINGS_LANE_COMMAND_CURSOR_H_
#define RIC_RINGS_LANE_COMMAND_CURSOR_H_

#include <stdint.h>
#include "rings_lane_command_dispatch.h"

namespace ric {
namespace rings_event {

enum LaneCommandCursorResult {
  kLaneCursorInvalid = -1,
  kLaneCursorNoCommandAtSample = 0,
  kLaneCursorCommandConsumed = 1
};

struct LaneCommandCursor {
  const LaneCommandSchedule* schedule;
  uint8_t next_index;
  uint16_t block_samples;
};

// Initialise only after the complete schedule has been built. Validation is
// read-only and failure leaves the caller's cursor unchanged.
inline bool InitLaneCommandCursor(const LaneCommandSchedule* schedule,
                                  uint16_t block_samples,
                                  LaneCommandCursor* cursor) {
  if (!schedule || !cursor || block_samples == 0u ||
      schedule->polyphony == 0u ||
      schedule->polyphony > kGroupAllocatorVoices ||
      schedule->ordered_count > kLaneDispatchMaxCommands ||
      schedule->global_count > kLaneDispatchMaxCommands) {
    return false;
  }
  uint16_t previous_offset = 0u;
  uint8_t expected_batch_index = 0u;
  uint8_t active_batch_count = 0u;
  for (uint8_t i = 0; i < schedule->ordered_count; ++i) {
    const VoiceCommand& command = schedule->ordered[i];
    const uint16_t offset = command.sample_offset;
    if (offset >= block_samples || (i && offset < previous_offset) ||
        !command.batch_count ||
        command.batch_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES ||
        command.batch_kind < kVoiceBatchNoteGroup ||
        command.batch_kind > kVoiceBatchMidiRelease ||
        command.batch_index != expected_batch_index ||
        command.reset_before_note_on > 1u) {
      return false;
    }
    if (expected_batch_index == 0u) {
      active_batch_count = command.batch_count;
    } else {
      const VoiceCommand& first =
          schedule->ordered[i - expected_batch_index];
      if (command.batch_count != active_batch_count ||
          command.sample_offset != first.sample_offset ||
          (command.kind != first.kind &&
           !(first.batch_kind == kVoiceBatchNoteGroup &&
             first.source == RIC_RINGS_NOTE_SOURCE_SEQUENCER &&
             first.kind != kVoiceCommandRetrigger &&
             command.kind != kVoiceCommandRetrigger)) ||
          command.batch_kind != first.batch_kind) return false;
    }
    if (command.kind == kVoiceCommandStrum) {
      if (command.voice != kGlobalCommandVoice ||
          command.batch_count != 1u ||
          command.batch_kind != kVoiceBatchStrum ||
          command.trigger_mask == 0u ||
          (command.trigger_mask & static_cast<uint8_t>(~0x03u)) != 0u ||
          command.reset_before_note_on) return false;
    } else {
      if ((command.kind != kVoiceCommandNoteOn &&
           command.kind != kVoiceCommandNoteOff &&
           command.kind != kVoiceCommandRetrigger &&
           command.kind != kVoiceCommandPitch) ||
          (command.kind == kVoiceCommandPitch && !ValidPitchCommand(command)) ||
          command.voice >= schedule->polyphony ||
          command.owner_id == 0u || command.note > 127u ||
          (command.kind == kVoiceCommandNoteOn && command.velocity == 0u) ||
          (command.reset_before_note_on &&
           (command.kind != kVoiceCommandNoteOn ||
            command.batch_kind != kVoiceBatchNoteGroup)) ||
          command.batch_kind == kVoiceBatchStrum) return false;
      if (command.batch_kind == kVoiceBatchNoteGroup &&
          expected_batch_index > 0u) {
        const VoiceCommand& first =
            schedule->ordered[i - expected_batch_index];
        if (command.owner_id != first.owner_id ||
            command.source != first.source) return false;
        for (uint8_t j = 0u; j < expected_batch_index; ++j)
          if (schedule->ordered[i - expected_batch_index + j].voice ==
              command.voice) return false;
      }
    }
    previous_offset = offset;
    ++expected_batch_index;
    if (expected_batch_index == active_batch_count)
      expected_batch_index = 0u;
  }
  if (expected_batch_index != 0u) return false;
  LaneCommandCursor pending = {schedule, 0u, block_samples};
  *cursor = pending;
  return true;
}

// Called from the uninterrupted model sample loop. Repeated calls at the same
// sample consume all coincident events in their original transaction order.
// Advancing past an unconsumed event is an error, never a silent event drop.
inline LaneCommandCursorResult ConsumeLaneCommandAtSample(
    LaneCommandCursor* cursor, uint16_t sample_offset, VoiceCommand* command) {
  if (!cursor || !cursor->schedule || !command ||
      sample_offset >= cursor->block_samples ||
      cursor->next_index > cursor->schedule->ordered_count) {
    return kLaneCursorInvalid;
  }
  if (cursor->next_index == cursor->schedule->ordered_count) {
    return kLaneCursorNoCommandAtSample;
  }
  const VoiceCommand& next =
      cursor->schedule->ordered[cursor->next_index];
  if (next.sample_offset < sample_offset) return kLaneCursorInvalid;
  if (next.sample_offset > sample_offset) {
    return kLaneCursorNoCommandAtSample;
  }
  *command = next;
  ++cursor->next_index;
  return kLaneCursorCommandConsumed;
}

// Consume one complete transaction-action batch at an exact sample offset.
// Capacity/metadata errors leave both cursor and output unchanged. This is the
// renderer-facing primitive: a chord is never exposed as a sequence of partial
// note commands that could be rendered between members.
inline LaneCommandCursorResult ConsumeLaneCommandBatchAtSample(
    LaneCommandCursor* cursor, uint16_t sample_offset,
    VoiceCommand* commands, uint8_t capacity, uint8_t* command_count) {
  if (!cursor || !cursor->schedule || !command_count ||
      sample_offset >= cursor->block_samples ||
      cursor->next_index > cursor->schedule->ordered_count) {
    return kLaneCursorInvalid;
  }
  if (cursor->next_index == cursor->schedule->ordered_count)
    return kLaneCursorNoCommandAtSample;
  const VoiceCommand& first = cursor->schedule->ordered[cursor->next_index];
  if (first.sample_offset < sample_offset) return kLaneCursorInvalid;
  if (first.sample_offset > sample_offset) return kLaneCursorNoCommandAtSample;
  const uint8_t count = first.batch_count;
  if (!count || count > RIC_RINGS_NOTE_GROUP_MAX_NOTES ||
      first.batch_index != 0u || count > capacity || !commands)
    return kLaneCursorInvalid;
  if (static_cast<uint16_t>(cursor->next_index) + count >
      cursor->schedule->ordered_count) return kLaneCursorInvalid;
  for (uint8_t i = 0; i < count; ++i) {
    const VoiceCommand& item = cursor->schedule->ordered[cursor->next_index + i];
    if (item.sample_offset != sample_offset || item.batch_count != count ||
        item.batch_index != i || (item.kind != first.kind &&
         !(first.batch_kind == kVoiceBatchNoteGroup &&
           first.source == RIC_RINGS_NOTE_SOURCE_SEQUENCER &&
           first.kind != kVoiceCommandRetrigger &&
           item.kind != kVoiceCommandRetrigger)) ||
        item.batch_kind != first.batch_kind) return kLaneCursorInvalid;
  }
  for (uint8_t i = 0; i < count; ++i)
    commands[i] = cursor->schedule->ordered[cursor->next_index + i];
  cursor->next_index = static_cast<uint8_t>(cursor->next_index + count);
  *command_count = count;
  return kLaneCursorCommandConsumed;
}

inline bool LaneCommandCursorComplete(const LaneCommandCursor* cursor) {
  return cursor && cursor->schedule &&
      cursor->next_index == cursor->schedule->ordered_count;
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_LANE_COMMAND_CURSOR_H_
