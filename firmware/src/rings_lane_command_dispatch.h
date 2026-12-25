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
      command.reset_before_note_on == 0u &&
      command.batch_kind == kVoiceBatchNoteGroup;
}

// Routes NOTE_ON/OFF/RETRIGGER/PITCH to their allocated persistent lane. STRUM
// remains a global, sample-positioned action: the Part renderer decides which
// lane(s) receive it according to the selected model and upstream semantics.
// Input commands must already be globally ordered by nondecreasing offset.
// Equal-offset order is retained exactly. Failure leaves schedule unchanged.
// Convert either the internal command type or the stable C ABI record into
// one bounded native value. This lets the ISR schedule ABI commands directly
// without staging a 64-command (approximately 1 KiB) temporary array on stack.
template <typename SourceCommand>
inline VoiceCommand LaneCommandCopy(const SourceCommand& source) {
  VoiceCommand command = {};
  command.sample_offset = source.sample_offset;
  command.owner_id = source.owner_id;
  command.kind = source.kind;
  command.source = source.source;
  command.voice = source.voice;
  command.note = source.note;
  command.velocity = source.velocity;
  command.trigger_mask = source.trigger_mask;
  command.batch_index = source.batch_index;
  command.batch_count = source.batch_count;
  command.batch_kind = source.batch_kind;
  command.reset_before_note_on = source.reset_before_note_on;
  return command;
}

template <typename SourceCommand>
inline bool BuildLaneCommandSchedule(
    uint8_t polyphony, const SourceCommand* commands, size_t command_count,
    LaneCommandSchedule* schedule) {
  if (!schedule || polyphony == 0u ||
      polyphony > kGroupAllocatorVoices ||
      command_count > kLaneDispatchMaxCommands ||
      (command_count && !commands)) return false;

  // First pass validates the complete stream using only small counters. This
  // preserves the all-or-nothing contract without a 5+ KiB stack copy of the
  // LaneCommandSchedule. The destination is untouched until validation ends.
  uint8_t lane_counts[kGroupAllocatorVoices] = {};
  uint8_t global_count = 0u;
  uint16_t previous_offset = 0u;
  uint16_t batch_offset = 0u;
  uint16_t batch_owner_id = 0u;
  uint8_t expected_batch_index = 0u;
  uint8_t active_batch_count = 0u;
  uint8_t active_batch_kind = 0u;
  uint8_t active_command_kind = 0u;
  uint8_t batch_source = 0u;
  uint8_t batch_voice_mask = 0u;

  for (size_t i = 0; i < command_count; ++i) {
    const VoiceCommand command = LaneCommandCopy(commands[i]);
    if (i && command.sample_offset < previous_offset) return false;
    previous_offset = command.sample_offset;

    const uint8_t batch_member_index = expected_batch_index;
    if (!command.batch_count ||
        command.batch_kind < kVoiceBatchNoteGroup ||
        command.batch_kind > kVoiceBatchMidiRelease ||
        command.batch_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES ||
        command.batch_index != expected_batch_index) return false;

    if (expected_batch_index == 0u) {
      active_batch_count = command.batch_count;
      active_batch_kind = command.batch_kind;
      active_command_kind = command.kind;
      batch_offset = command.sample_offset;
      batch_owner_id = command.owner_id;
      batch_source = command.source;
      batch_voice_mask = 0u;
    } else if (command.batch_count != active_batch_count ||
               command.sample_offset != batch_offset ||
               (command.kind != active_command_kind &&
                !(active_batch_kind == kVoiceBatchNoteGroup &&
                  batch_source == RIC_RINGS_NOTE_SOURCE_SEQUENCER &&
                  active_command_kind != kVoiceCommandRetrigger &&
                  command.kind != kVoiceCommandRetrigger)) ||
               command.batch_kind != active_batch_kind) {
      return false;
    }

    ++expected_batch_index;
    if (expected_batch_index == active_batch_count)
      expected_batch_index = 0u;

    if (command.kind == kVoiceCommandStrum) {
      if (command.reset_before_note_on != 0u ||
          command.voice != kGlobalCommandVoice ||
          command.batch_count != 1u ||
          command.batch_kind != kVoiceBatchStrum ||
          command.trigger_mask == 0u ||
          (command.trigger_mask & static_cast<uint8_t>(~0x03u)) != 0u ||
          global_count >= kLaneDispatchMaxCommands) return false;
      ++global_count;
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
        command.batch_kind == kVoiceBatchStrum ||
        command.owner_id == 0u ||
        (command.kind == kVoiceCommandNoteOn && command.velocity == 0u))
      return false;

    if (command.batch_kind == kVoiceBatchNoteGroup) {
      if (batch_member_index > 0u &&
          (command.owner_id != batch_owner_id ||
           command.source != batch_source)) return false;
      const uint8_t voice_bit = static_cast<uint8_t>(1u << command.voice);
      if (batch_voice_mask & voice_bit) return false;
      batch_voice_mask = static_cast<uint8_t>(batch_voice_mask | voice_bit);
    }

    if (lane_counts[command.voice] >= kLaneDispatchMaxCommands) return false;
    ++lane_counts[command.voice];
  }

  if (expected_batch_index != 0u) return false;

  // Second pass cannot fail: all counts and routing constraints were checked
  // above. Write only live prefixes; stale entries beyond each count are
  // intentionally unspecified and never observed by a consumer.
  schedule->polyphony = polyphony;
  schedule->ordered_count = static_cast<uint8_t>(command_count);
  schedule->global_count = global_count;
  for (uint8_t voice = 0u; voice < kGroupAllocatorVoices; ++voice)
    schedule->lane_counts[voice] = 0u;

  uint8_t global_write = 0u;
  for (size_t i = 0; i < command_count; ++i) {
    const VoiceCommand command = LaneCommandCopy(commands[i]);
    schedule->ordered[i] = command;
    if (command.kind == kVoiceCommandStrum) {
      schedule->global[global_write++] = command;
    } else {
      const uint8_t voice = command.voice;
      schedule->lanes[voice][schedule->lane_counts[voice]++] = command;
    }
  }
  return true;
}

// Preserve the original non-template entry point so legacy nullptr/zero-count
// calls remain well-formed while ABI callers select the templated overload.
inline bool BuildLaneCommandSchedule(
    uint8_t polyphony, const VoiceCommand* commands, size_t command_count,
    LaneCommandSchedule* schedule) {
  return BuildLaneCommandSchedule<VoiceCommand>(
      polyphony, commands, command_count, schedule);
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_LANE_COMMAND_DISPATCH_H_
