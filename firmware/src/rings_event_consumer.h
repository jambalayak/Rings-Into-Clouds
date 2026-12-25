// SPDX-License-Identifier: GPL-3.0-only
// Bounded bridge from validated block transactions to per-voice DSP commands.
// This adapter does not render audio; the caller consumes commands at offsets.
#ifndef RIC_RINGS_EVENT_CONSUMER_H_
#define RIC_RINGS_EVENT_CONSUMER_H_

#include <stddef.h>
#include <stdint.h>
#include "rings_event_transaction.h"
#include "rings_note_group_allocator.h"

namespace ric {
namespace rings_event {

enum {
  kVoiceCommandNoteOn = 1u,
  kVoiceCommandNoteOff = 2u,
  kVoiceCommandRetrigger = 3u,
  kVoiceCommandStrum = 4u,
  kVoiceCommandPitch = 5u
};
enum {
  kVoiceBatchNoteGroup = 1u,
  kVoiceBatchStrum = 2u,
  kVoiceBatchReleaseAll = 3u,
  kVoiceBatchMidiRelease = 4u
};

struct VoiceCommand {
  uint16_t sample_offset;
  uint16_t owner_id;
  uint8_t kind;
  uint8_t source;
  uint8_t voice;
  uint8_t note;
  uint8_t velocity;
  uint8_t trigger_mask;
  // Commands emitted by one transaction action form an indivisible batch.
  // The DSP renderer applies the complete batch before rendering this sample.
  uint8_t batch_index;
  uint8_t batch_count;
  uint8_t batch_kind;
  // Explicit DSP lifecycle instruction for a lane deliberately stolen by
  // allocation. The DSP adapter resets only this lane immediately before
  // applying this NOTE_ON excitation; ordinary commands leave it zero.
  uint8_t reset_before_note_on;
};

// A pitch update cannot follow a same-sample excitation on its lane:
// frequency-event coalescing would otherwise overwrite that trigger pitch.
// Track this in each transaction preflight and again after rate mapping.
struct VoiceCommandPitchOrder {
  uint16_t offset;
  uint8_t triggered_lanes;
};

inline bool AcceptVoiceCommandPitchOrder(VoiceCommandPitchOrder* order,
    uint16_t offset, uint8_t kind, uint8_t voice) {
  if (order->offset != offset) {
    order->offset = offset;
    order->triggered_lanes = 0u;
  }
  if (kind == kVoiceCommandStrum) return true;
  if (voice >= kGroupAllocatorVoices) return false;
  const uint8_t bit = static_cast<uint8_t>(1u << voice);
  if (kind == kVoiceCommandPitch)
    return (order->triggered_lanes & bit) == 0u;
  if (kind == kVoiceCommandNoteOn || kind == kVoiceCommandRetrigger)
    order->triggered_lanes = static_cast<uint8_t>(order->triggered_lanes | bit);
  return true;
}

// Consume exactly one globally ordered transaction action.
// Returns 1 when an action was consumed, 0 at end-of-block, and -1 on error.
// On error, cursor, allocator, output array, and output_count remain unchanged.
// The caller owns all storage; no heap or unbounded work is used.
inline int ConsumeNextAction(
    const ric_rings_event_transaction_t& transaction,
    ric_rings_event_cursor_t* cursor,
    GroupAllocatorState* allocator,
    VoiceCommand* output,
    size_t output_capacity,
    size_t* output_count) {
  if (!cursor || !allocator || !output_count ||
      !transaction.validated || !GroupAllocatorValid(*allocator) ||
      *output_count > output_capacity ||
      (output_capacity && !output)) return -1;

  ric_rings_event_cursor_t next_cursor = *cursor;
  GroupAllocatorState next_allocator = *allocator;
  ric_rings_event_action_t action = {};
  if (!ric_rings_event_transaction_next(
          &transaction, &next_cursor, &action)) return 0;

  VoiceCommand pending[RIC_RINGS_NOTE_GROUP_MAX_NOTES > 4u ? 4u : RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {};
  size_t pending_count = 0;
  uint8_t pending_batch_kind = 0u;

  if (action.kind == RIC_RINGS_ACTION_NOTE_GROUP) {
    pending_batch_kind = kVoiceBatchNoteGroup;
    if (action.group.kind == RIC_RINGS_NOTE_CHORD_SLIDE) {
      ChordSlideAllocation slide = {};
      if (!GroupAllocatorSlideSequencerChord(&next_allocator,
          action.group.source, action.group.owner_id, action.group.notes,
          action.group.note_count, &slide)) return -1;
      for (size_t i = 0; i < slide.count; ++i) {
        const ChordSlideAction& step = slide.actions[i];
        VoiceCommand& command = pending[pending_count++];
        command.sample_offset = action.sample_offset;
        command.owner_id = action.group.owner_id;
        command.source = action.group.source;
        command.voice = step.voice;
        command.note = step.note;
        command.kind = step.kind == RIC_RINGS_NOTE_PITCH ? kVoiceCommandPitch :
            step.kind == RIC_RINGS_NOTE_OFF ? kVoiceCommandNoteOff : kVoiceCommandNoteOn;
        command.velocity = step.kind == RIC_RINGS_NOTE_ON ? action.group.velocity : 0u;
        command.reset_before_note_on = step.reset_before_note_on;
      }
    } else {
    GroupAllocation allocation = {};
    if (!GroupAllocatorApplyGroup(
            &next_allocator, action.group, transaction.midi.block_samples,
            &allocation)) return -1;
    uint8_t command_kind = action.group.kind == RIC_RINGS_NOTE_ON
        ? kVoiceCommandNoteOn
        : (action.group.kind == RIC_RINGS_NOTE_OFF
            ? kVoiceCommandNoteOff : (action.group.kind == RIC_RINGS_NOTE_PITCH
                ? kVoiceCommandPitch : kVoiceCommandRetrigger));
    for (size_t i = 0; i < allocation.count; ++i) {
      VoiceCommand& command = pending[pending_count++];
      command.sample_offset = action.sample_offset;
      command.owner_id = action.group.owner_id;
      command.kind = command_kind;
      command.source = action.group.source;
      command.voice = allocation.voices[i];
      command.note = action.group.notes[i];
      command.velocity = action.group.velocity;
      for (size_t stolen = 0; stolen < allocation.stolen_count; ++stolen) {
        if (allocation.stolen_voices[stolen] == command.voice) {
          command.reset_before_note_on = 1u;
          break;
        }
      }
    }
    }
  } else if (action.kind == RIC_RINGS_ACTION_STRUM) {
    pending_batch_kind = kVoiceBatchStrum;
    VoiceCommand& command = pending[pending_count++];
    command.sample_offset = action.sample_offset;
    command.kind = kVoiceCommandStrum;
    command.voice = 0xffu;
    command.trigger_mask = action.strum.trigger_mask;
  } else if (action.kind == RIC_RINGS_ACTION_RELEASE_ALL) {
    pending_batch_kind = kVoiceBatchReleaseAll;
    for (size_t voice = 0; voice < next_allocator.polyphony; ++voice) {
      const GroupVoice& owned = next_allocator.voices[voice];
      if (!owned.owned) continue;
      VoiceCommand& command = pending[pending_count++];
      command.sample_offset = action.sample_offset;
      command.owner_id = owned.owner_id;
      command.kind = kVoiceCommandNoteOff;
      command.source = owned.source;
      command.voice = static_cast<uint8_t>(voice);
      command.note = owned.note;
      command.velocity = 0u;
    }
    if (!GroupAllocatorReleaseAll(&next_allocator)) return -1;
  } else if (action.kind == RIC_RINGS_ACTION_MIDI_RELEASE_MASK) {
    pending_batch_kind = kVoiceBatchMidiRelease;
    const ric_rings_midi_bulk_release_t& release = action.midi_bulk;
    for (size_t voice = 0; voice < next_allocator.polyphony; ++voice) {
      const GroupVoice& owned = next_allocator.voices[voice];
      if (!owned.owned || owned.source != RIC_RINGS_NOTE_SOURCE_MIDI)
        continue;
      const uint16_t zero_based = static_cast<uint16_t>(owned.owner_id - 1u);
      const uint8_t channel = static_cast<uint8_t>(zero_based / 128u);
      const uint8_t source_note = static_cast<uint8_t>(zero_based % 128u);
      if (channel != release.channel ||
          !ric_rings_midi_owner_mask_has(release.owners, source_note)) continue;
      VoiceCommand& command = pending[pending_count++];
      command.sample_offset = action.sample_offset;
      command.owner_id = owned.owner_id;
      command.kind = kVoiceCommandNoteOff;
      command.source = owned.source;
      command.voice = static_cast<uint8_t>(voice);
      command.note = owned.note;
      command.velocity = 0u;
    }
    if (!GroupAllocatorReleaseMidiMask(
            &next_allocator, release, transaction.midi.block_samples))
      return -1;
  } else {
    return -1;
  }

  if (pending_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES) return -1;
  for (size_t i = 0; i < pending_count; ++i) {
    pending[i].batch_index = static_cast<uint8_t>(i);
    pending[i].batch_count = static_cast<uint8_t>(pending_count);
    pending[i].batch_kind = pending_batch_kind;
  }
  if (pending_count > output_capacity - *output_count) return -1;
  for (size_t i = 0; i < pending_count; ++i)
    output[*output_count + i] = pending[i];
  *output_count += pending_count;
  *cursor = next_cursor;
  *allocator = next_allocator;
  return 1;
}

// Preflight and consume a complete validated transaction before rendering.
// This prevents a later owner/group semantic error from leaving earlier actions
// committed to the allocator. The first pass is read-only with respect to caller
// state/output; the second pass is deterministic and writes only after capacity
// and every action have been proven acceptable.
inline int ConsumeTransaction(
    const ric_rings_event_transaction_t& transaction,
    ric_rings_event_cursor_t* cursor,
    GroupAllocatorState* allocator,
    VoiceCommand* output,
    size_t output_capacity,
    size_t* output_count) {
  if (!cursor || !allocator || !output_count ||
      !transaction.validated || !GroupAllocatorValid(*allocator) ||
      *output_count > output_capacity ||
      (output_capacity && !output)) return -1;

  ric_rings_event_cursor_t check_cursor = *cursor;
  GroupAllocatorState check_allocator = *allocator;
  size_t required = 0u;
  VoiceCommandPitchOrder order = {};
  for (;;) {
    VoiceCommand action_output[4] = {};
    size_t action_count = 0u;
    const int result = ConsumeNextAction(
        transaction, &check_cursor, &check_allocator,
        action_output, 4u, &action_count);
    if (result < 0) return -1;
    if (result == 0) break;
    if (action_count > output_capacity - *output_count - required)
      return -1;
    for (size_t i = 0u; i < action_count; ++i) {
      const VoiceCommand& command = action_output[i];
      if (!AcceptVoiceCommandPitchOrder(&order, command.sample_offset,
                                       command.kind, command.voice)) return -1;
    }
    required += action_count;
  }

  // The same deterministic action sequence was just preflighted against
  // private state. Do not expose partial allocator/cursor changes to caller.
  ric_rings_event_cursor_t next_cursor = *cursor;
  GroupAllocatorState next_allocator = *allocator;
  size_t next_count = *output_count;
  for (;;) {
    const int result = ConsumeNextAction(
        transaction, &next_cursor, &next_allocator,
        output, output_capacity, &next_count);
    if (result < 0) return -1;  // unreachable absent memory corruption/concurrency
    if (result == 0) break;
  }
  *cursor = next_cursor;
  *allocator = next_allocator;
  *output_count = next_count;
  return 1;
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_EVENT_CONSUMER_H_
