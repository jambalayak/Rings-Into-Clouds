// SPDX-License-Identifier: GPL-3.0-only
// Bounded routing of validated voice commands to persistent Rings DSP lanes.
#ifndef RIC_RINGS_LANE_COMMAND_DISPATCH_H_
#define RIC_RINGS_LANE_COMMAND_DISPATCH_H_

#include <stddef.h>
#include <stdint.h>
#include "rings_event_consumer.h"

namespace ric {
namespace rings_event {

static const size_t kLaneDispatchMaxCommands = 64u;
static const uint8_t kGlobalCommandVoice = 0xffu;

struct LaneCommandSchedule {
  VoiceCommand lanes[kGroupAllocatorVoices][kLaneDispatchMaxCommands];
  VoiceCommand global[kLaneDispatchMaxCommands];
  // Stable merged stream for renderers that must interleave lane events and
  // global actions (notably strums) at the original sample offsets.
  VoiceCommand ordered[kLaneDispatchMaxCommands];
  uint8_t ordered_count;
  uint8_t lane_counts[kGroupAllocatorVoices];
  uint8_t global_count;
  uint8_t polyphony;
};

// PITCH carries only a retune for an existing sequencer owner. Owner lifetime
// is checked by the renderer, not the stateless schedule builder.
inline bool ValidPitchCommand(const VoiceCommand& command) {
  return command.source == RIC_RINGS_NOTE_SOURCE_SEQUENCER &&
      command.velocity == 0u && command.trigger_mask == 0u &&
      command.reset_before_note_on == 0u && command.batch_count == 1u &&
      command.batch_kind == kVoiceBatchNoteGroup;
}

// Routes NOTE_ON/OFF/RETRIGGER/PITCH to their allocated persistent lane. STRUM
// remains a global, sample-positioned action: the Part renderer decides which
// lane(s) receive it according to the selected model and upstream semantics.
// Input commands must already be globally ordered by nondecreasing offset.
// Equal-offset order is retained exactly. Failure leaves schedule unchanged.
inline bool BuildLaneCommandSchedule(
    uint8_t polyphony, const VoiceCommand* commands, size_t command_count,
    LaneCommandSchedule* schedule) {
  if (!schedule || polyphony == 0u ||
      polyphony > kGroupAllocatorVoices ||
      command_count > kLaneDispatchMaxCommands ||
      (command_count && !commands)) return false;

  LaneCommandSchedule pending = {};
  pending.polyphony = polyphony;
  uint16_t previous_offset = 0u;
  uint8_t expected_batch_index = 0u;
  uint8_t active_batch_count = 0u;
  for (size_t i = 0; i < command_count; ++i) {
    const VoiceCommand& command = commands[i];
    if (i && command.sample_offset < previous_offset) return false;
    previous_offset = command.sample_offset;
    const uint8_t batch_member_index = expected_batch_index;
    if (!command.batch_count || command.batch_kind < kVoiceBatchNoteGroup ||
        command.batch_kind > kVoiceBatchMidiRelease ||
        command.batch_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES ||
        command.batch_index != expected_batch_index) return false;
    if (expected_batch_index == 0u) {
      active_batch_count = command.batch_count;
    } else if (command.batch_count != active_batch_count ||
               command.sample_offset != pending.ordered[i - expected_batch_index].sample_offset ||
               command.kind != pending.ordered[i - expected_batch_index].kind ||
               command.batch_kind != pending.ordered[i - expected_batch_index].batch_kind) {
      return false;
    }
    ++expected_batch_index;
    if (expected_batch_index == active_batch_count) expected_batch_index = 0u;
    // Keep the original cross-lane/global ordering as well as the indexes
    // below. Per-lane lists alone cannot reconstruct interleaved actions.
    pending.ordered[pending.ordered_count++] = command;

    if (command.kind == kVoiceCommandStrum) {
      if (command.voice != kGlobalCommandVoice || command.batch_count != 1u ||
          command.batch_kind != kVoiceBatchStrum ||
          command.trigger_mask == 0u ||
          (command.trigger_mask & static_cast<uint8_t>(~0x03u)) != 0u ||
          pending.global_count >= kLaneDispatchMaxCommands) return false;
      pending.global[pending.global_count++] = command;
      continue;
    }

    if (command.kind != kVoiceCommandNoteOn &&
        command.kind != kVoiceCommandNoteOff &&
        command.kind != kVoiceCommandRetrigger &&
        command.kind != kVoiceCommandPitch) return false;
    if (command.kind == kVoiceCommandPitch && !ValidPitchCommand(command))
      return false;
    if (command.reset_before_note_on > 1u ||
        (command.reset_before_note_on &&
         (command.kind != kVoiceCommandNoteOn ||
          command.batch_kind != kVoiceBatchNoteGroup))) return false;
    if (command.voice >= polyphony || command.note > 127u ||
        (command.batch_kind == kVoiceBatchStrum) ||
        command.owner_id == 0u ||
        (command.kind == kVoiceCommandNoteOn && command.velocity == 0u))
      return false;
    if (command.batch_kind == kVoiceBatchNoteGroup && batch_member_index > 0u) {
      const VoiceCommand& first = pending.ordered[i - batch_member_index];
      if (command.owner_id != first.owner_id || command.source != first.source)
        return false;
      for (uint8_t j = 0u; j < batch_member_index; ++j)
        if (pending.ordered[i - batch_member_index + j].voice == command.voice)
          return false;
    }
    const uint8_t lane = command.voice;
    const uint8_t count = pending.lane_counts[lane];
    if (count >= kLaneDispatchMaxCommands) return false;
    pending.lanes[lane][count] = command;
    pending.lane_counts[lane] = static_cast<uint8_t>(count + 1u);
  }

  if (expected_batch_index != 0u) return false;
  *schedule = pending;
  return true;
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_LANE_COMMAND_DISPATCH_H_
