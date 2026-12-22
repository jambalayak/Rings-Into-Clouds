// SPDX-License-Identifier: GPL-3.0-only
// Bounded DSP-facing per-lane timeline derived from validated Rings commands.
#ifndef RIC_RINGS_MODAL_LANE_TIMELINE_H_
#define RIC_RINGS_MODAL_LANE_TIMELINE_H_

#include <stddef.h>
#include <stdint.h>
#include "rings_lane_command_dispatch.h"

namespace ric {
namespace rings_event {

inline bool SameLaneCommand(const VoiceCommand& a,
                            const VoiceCommand& b) {
  return a.sample_offset == b.sample_offset &&
      a.owner_id == b.owner_id && a.kind == b.kind &&
      a.source == b.source && a.voice == b.voice &&
      a.note == b.note && a.velocity == b.velocity &&
      a.trigger_mask == b.trigger_mask &&
      a.reset_before_note_on == b.reset_before_note_on;
}

struct ModalLaneTimeline {
  uint8_t polyphony;
  uint8_t lane_counts[kGroupAllocatorVoices];
  uint8_t global_count;
  // Preserve cross-lane/global ordering for the eventual single Part cursor.
  uint8_t ordered_count;
  VoiceCommand ordered[kLaneDispatchMaxCommands];
  VoiceCommand lanes[kGroupAllocatorVoices][kLaneDispatchMaxCommands];
  VoiceCommand global[kLaneDispatchMaxCommands];
};

// Build a stable, bounded DSP-facing view of the validated command stream.
// NOTE_OFF is retained as a lane event; it releases logical ownership but
// deliberately does not imply clearing the resonator or its natural tail.
// STRUM remains global because Rings model-specific excitation policy decides
// how it affects the already allocated lanes. Failure leaves *timeline
// byte-for-byte unchanged.
inline bool BuildModalLaneTimeline(
    const LaneCommandSchedule& schedule, uint16_t block_samples,
    ModalLaneTimeline* timeline) {
  if (!timeline || block_samples == 0u ||
      schedule.polyphony == 0u ||
      schedule.polyphony > kGroupAllocatorVoices ||
      schedule.ordered_count > kLaneDispatchMaxCommands ||
      schedule.global_count > kLaneDispatchMaxCommands) {
    return false;
  }

  // Validate the source schedule's partition as well as its merged stream.
  // A corrupted per-lane copy must not silently diverge from the commands the
  // renderer will actually consume.
  size_t partitioned_count = schedule.global_count;
  if (schedule.global_count > kLaneDispatchMaxCommands) return false;
  for (uint8_t lane = 0; lane < schedule.polyphony; ++lane) {
    if (schedule.lane_counts[lane] > kLaneDispatchMaxCommands) return false;
    partitioned_count += schedule.lane_counts[lane];
  }
  if (partitioned_count != schedule.ordered_count) return false;

  ModalLaneTimeline pending = {};
  pending.polyphony = schedule.polyphony;
  uint8_t lane_cursor[kGroupAllocatorVoices] = {};
  uint8_t global_cursor = 0u;
  uint16_t previous_offset = 0u;
  for (uint8_t i = 0; i < schedule.ordered_count; ++i) {
    const VoiceCommand& command = schedule.ordered[i];
    if (command.sample_offset >= block_samples ||
        (i && command.sample_offset < previous_offset)) return false;
    previous_offset = command.sample_offset;
    pending.ordered[pending.ordered_count++] = command;

    if (command.kind == kVoiceCommandStrum) {
      if (command.voice != kGlobalCommandVoice ||
          command.trigger_mask == 0u ||
          (command.trigger_mask & static_cast<uint8_t>(~0x03u)) != 0u ||
          global_cursor >= schedule.global_count ||
          !SameLaneCommand(command, schedule.global[global_cursor])) return false;
      pending.global[pending.global_count++] = command;
      ++global_cursor;
      continue;
    }

    if (command.kind != kVoiceCommandNoteOn &&
        command.kind != kVoiceCommandNoteOff &&
        command.kind != kVoiceCommandRetrigger) return false;
    if (command.voice >= schedule.polyphony || command.note > 127u ||
        command.owner_id == 0u ||
        (command.kind == kVoiceCommandNoteOn && command.velocity == 0u))
      return false;
    const uint8_t lane = command.voice;
    if (lane_cursor[lane] >= schedule.lane_counts[lane] ||
        !SameLaneCommand(command, schedule.lanes[lane][lane_cursor[lane]]))
      return false;
    pending.lanes[lane][pending.lane_counts[lane]++] = command;
    ++lane_cursor[lane];
  }

  if (pending.ordered_count != schedule.ordered_count ||
      pending.global_count != schedule.global_count ||
      global_cursor != schedule.global_count) return false;
  for (uint8_t lane = 0; lane < schedule.polyphony; ++lane) {
    if (pending.lane_counts[lane] != schedule.lane_counts[lane] ||
        lane_cursor[lane] != schedule.lane_counts[lane]) return false;
  }
  *timeline = pending;
  return true;
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_MODAL_LANE_TIMELINE_H_
