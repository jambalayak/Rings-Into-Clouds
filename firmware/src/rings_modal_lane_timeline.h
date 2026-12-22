// SPDX-License-Identifier: GPL-3.0-only
// Bounded DSP-facing per-lane timeline derived from validated Rings commands.
#ifndef RIC_RINGS_MODAL_LANE_TIMELINE_H_
#define RIC_RINGS_MODAL_LANE_TIMELINE_H_

#include <stddef.h>
#include <stdint.h>
#include "rings_lane_command_dispatch.h"

namespace ric {
namespace rings_event {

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

  ModalLaneTimeline pending = {};
  pending.polyphony = schedule.polyphony;
  uint16_t previous_offset = 0u;
  for (uint8_t i = 0; i < schedule.ordered_count; ++i) {
    const VoiceCommand& command = schedule.ordered[i];
    if (command.sample_offset >= block_samples ||
        (i && command.sample_offset < previous_offset)) {
      return false;
    }
    previous_offset = command.sample_offset;
    if (pending.ordered_count >= kLaneDispatchMaxCommands) return false;
    pending.ordered[pending.ordered_count++] = command;

    if (command.kind == kVoiceCommandStrum) {
      if (command.voice != kGlobalCommandVoice ||
          pending.global_count >= kLaneDispatchMaxCommands) {
        return false;
      }
      pending.global[pending.global_count++] = command;
      continue;
    }

    if (command.kind != kVoiceCommandNoteOn &&
        command.kind != kVoiceCommandNoteOff &&
        command.kind != kVoiceCommandRetrigger) {
      return false;
    }
    if (command.voice >= schedule.polyphony ||
        pending.lane_counts[command.voice] >= kLaneDispatchMaxCommands ||
        command.note > 127u) {
      return false;
    }
    pending.lanes[command.voice][pending.lane_counts[command.voice]++] =
        command;
  }

  if (pending.ordered_count != schedule.ordered_count ||
      pending.global_count != schedule.global_count) return false;
  for (uint8_t lane = 0; lane < schedule.polyphony; ++lane) {
    if (pending.lane_counts[lane] != schedule.lane_counts[lane]) return false;
  }
  *timeline = pending;
  return true;
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_MODAL_LANE_TIMELINE_H_
