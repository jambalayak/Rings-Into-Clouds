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

/* Caller-owned persistent scratch. Keep this in the audio consumer state,
 * not as an automatic variable on the audio stack. */
struct TransactionAbiScratch {
  VoiceCommand native[kLaneDispatchMaxCommands];
  ric_rings_voice_command_t abi[kLaneDispatchMaxCommands];
};

/* Expand one complete transaction using the shared owner allocator, then
 * translate its bounded commands into the fixed 16-byte public ABI records.
 * The caller's cursor and allocator are committed only on success. Scratch
 * contents are unspecified on failure and must not be submitted to the DSP.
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

  ric_rings_event_cursor_t next_cursor = *cursor;
  GroupAllocatorState next_allocator = *allocator;
  size_t native_count = 0u;
  if (ConsumeTransaction(transaction, &next_cursor, &next_allocator,
          scratch->native, kLaneDispatchMaxCommands, &native_count) < 0)
    return false;
  if (native_count > kLaneDispatchMaxCommands)
    return false;

  for (size_t i = 0u; i < native_count; ++i) {
    const VoiceCommand& source = scratch->native[i];
    if (source.kind == kVoiceCommandStrum ||
        source.kind < kVoiceCommandNoteOn ||
        source.kind > kVoiceCommandRetrigger ||
        source.reset_before_note_on != 0u)
      return false;
    ric_rings_voice_command_t& command = scratch->abi[i];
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

  *output_count = native_count;
  *cursor = next_cursor;
  *allocator = next_allocator;
  return true;
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_EVENT_ABI_ADAPTER_H_
