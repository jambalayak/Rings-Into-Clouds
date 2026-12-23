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

/* Expand one complete transaction using the shared owner allocator, then
 * translate its bounded commands into the fixed 16-byte public ABI records.
 * The caller's cursor, allocator, output and count are committed together.
 *
 * Global T1/T3 STRUM actions are deliberately rejected: the Part owner-command
 * ABI requires lane-addressed one-shot NOTE_ON/OFF commands instead.
 */
inline bool BuildAbiCommandsFromTransaction(
    const ric_rings_event_transaction_t& transaction,
    ric_rings_event_cursor_t* cursor,
    GroupAllocatorState* allocator,
    ric_rings_voice_command_t* output,
    size_t output_capacity,
    size_t* output_count) {
  if (!cursor || !allocator || !output_count ||
      *output_count > output_capacity ||
      (output_capacity && !output)) return false;

  ric_rings_event_cursor_t next_cursor = *cursor;
  GroupAllocatorState next_allocator = *allocator;
  VoiceCommand native_commands[kLaneDispatchMaxCommands] = {};
  size_t native_count = 0u;
  if (ConsumeTransaction(transaction, &next_cursor, &next_allocator,
          native_commands, kLaneDispatchMaxCommands, &native_count) < 0)
    return false;
  if (native_count > output_capacity - *output_count)
    return false;

  ric_rings_voice_command_t pending[kLaneDispatchMaxCommands] = {};
  for (size_t i = 0u; i < native_count; ++i) {
    const VoiceCommand& source = native_commands[i];
    if (source.kind == kVoiceCommandStrum ||
        source.kind < kVoiceCommandNoteOn ||
        source.kind > kVoiceCommandRetrigger ||
        source.reset_before_note_on != 0u)
      return false;
    ric_rings_voice_command_t& command = pending[i];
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
    command.reset_before_note_on = 0u;
    command.reserved[0] = command.reserved[1] = 0u;
  }

  for (size_t i = 0u; i < native_count; ++i)
    output[*output_count + i] = pending[i];
  *output_count += native_count;
  *cursor = next_cursor;
  *allocator = next_allocator;
  return true;
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_EVENT_ABI_ADAPTER_H_
