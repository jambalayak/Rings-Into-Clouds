/* SPDX-License-Identifier: GPL-3.0-only
 * Atomic adapter from a validated FM-1 Rings transaction to the public
 * owner-command C ABI. It does not render audio or advance rate converters.
 */
#ifndef RIC_RINGS_EVENT_ABI_ADAPTER_H_
#define RIC_RINGS_EVENT_ABI_ADAPTER_H_

#include <stddef.h>
#include <stdint.h>
#include "rings_clouds_abi.h"
#include "rings_lane_command_dispatch.h"

namespace ric {
namespace rings_event {

/* Caller-owned persistent output scratch. Keep this in the audio consumer
 * state, not as an automatic variable on the audio stack. */
struct TransactionAbiScratch {
  ric_rings_voice_command_t abi[kLaneDispatchMaxCommands];
};

/* Expand one complete transaction using the shared owner allocator, then
 * translate its bounded commands into the fixed 16-byte public ABI records.
 * A read-only preflight proves the entire transaction can be consumed; a
 * second deterministic pass fills scratch. Caller cursor/allocator/count are
 * committed together only after both passes succeed.
 *
 * Global T1/T3 STRUM actions are deliberately rejected: the Part owner-command
 * ABI requires lane-addressed one-shot NOTE_ON/OFF commands instead.
 */
inline bool BuildAbiCommandsFromTransaction(
    const ric_rings_event_transaction_t& transaction,
    ric_rings_event_cursor_t* cursor,
    GroupAllocatorState* allocator,
    TransactionAbiScratch* scratch,
    size_t* output_count) {
  if (!cursor || !allocator || !scratch || !output_count)
    return false;

  ric_rings_event_cursor_t check_cursor = *cursor;
  GroupAllocatorState check_allocator = *allocator;
  size_t required = 0u;
  VoiceCommandPitchOrder order = {};
  for (;;) {
    VoiceCommand action_commands[RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {};
    size_t action_count = 0u;
    const int result = ConsumeNextAction(
        transaction, &check_cursor, &check_allocator,
        action_commands, RIC_RINGS_NOTE_GROUP_MAX_NOTES, &action_count);
    if (result < 0) return false;
    if (result == 0) break;
    if (action_count > kLaneDispatchMaxCommands - required)
      return false;
    for (size_t i = 0u; i < action_count; ++i) {
      const VoiceCommand& command = action_commands[i];
      if (command.kind == kVoiceCommandStrum ||
          command.kind < kVoiceCommandNoteOn ||
          (command.kind > kVoiceCommandRetrigger && command.kind != kVoiceCommandPitch) ||
          !AcceptVoiceCommandPitchOrder(&order, command.sample_offset,
                                        command.kind, command.voice) ||
          command.reset_before_note_on > 1u ||
          (command.reset_before_note_on &&
           (command.kind != kVoiceCommandNoteOn ||
            command.voice >= check_allocator.polyphony)))
        return false;
      // Duplicate reset markers are checked by OwnerStreamProcess after
      // sample-rate mapping, per actual 24-frame DSP chunk. Do not reject a
      // valid second steal of the same lane in a later chunk here.
    }
    required += action_count;
  }

  ric_rings_event_cursor_t next_cursor = *cursor;
  GroupAllocatorState next_allocator = *allocator;
  size_t next_count = 0u;
  for (;;) {
    VoiceCommand action_commands[RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {};
    size_t action_count = 0u;
    const int result = ConsumeNextAction(
        transaction, &next_cursor, &next_allocator,
        action_commands, RIC_RINGS_NOTE_GROUP_MAX_NOTES, &action_count);
    if (result < 0) return false;  // unreachable absent concurrent mutation
    if (result == 0) break;
    for (size_t i = 0u; i < action_count; ++i) {
      const VoiceCommand& source = action_commands[i];
      ric_rings_voice_command_t& command = scratch->abi[next_count++];
      command.sample_offset = source.sample_offset;
      command.owner_id = source.owner_id;
      command.kind = source.kind;
      command.source = source.source;
      command.voice = source.voice;
      command.note = source.note;
      command.velocity = source.velocity;
      command.trigger_mask = 0u;
      command.batch_index = source.batch_index;
      command.batch_count = source.batch_count;
      command.batch_kind = source.batch_kind;
      command.reset_before_note_on = source.reset_before_note_on;
      command.reserved[0] = command.reserved[1] = 0u;
    }
  }

  *output_count = next_count;
  *cursor = next_cursor;
  *allocator = next_allocator;
  return true;
}


// Call once after a successful DSP render. Query every candidate first so an
// unavailable/invalid DSP result cannot leave a partially updated allocator.
// A lane is marked reusable only when the production DSP explicitly reports
// drained=1; ownership and active tails are never inferred from elapsed time.
inline bool GroupAllocatorMarkDspDrainedLanes(GroupAllocatorState* allocator) {
  if (!allocator || !GroupAllocatorValid(*allocator)) return false;
  uint8_t confirmed[kGroupAllocatorVoices] = {};
  for (uint8_t voice = 0u; voice < allocator->polyphony; ++voice) {
    const GroupVoice& state = allocator->voices[voice];
    if (state.owned || !state.tail_active) continue;
    uint32_t drained = 0u;
    if (ric_rings_voice_tail_drained(voice, &drained) != 0 || drained > 1u)
      return false;
    confirmed[voice] = static_cast<uint8_t>(drained);
  }
  for (uint8_t voice = 0u; voice < allocator->polyphony; ++voice) {
    if (confirmed[voice] &&
        !GroupAllocatorMarkTailDrained(allocator, voice)) return false;
  }
  return true;
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_EVENT_ABI_ADAPTER_H_
