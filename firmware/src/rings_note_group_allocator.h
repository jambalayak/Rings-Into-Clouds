// SPDX-License-Identifier: GPL-3.0-only
// Bounded, host-testable note-group voice allocation model.
// This is not connected to the firmware audio path.
#ifndef RIC_RINGS_NOTE_GROUP_ALLOCATOR_H_
#define RIC_RINGS_NOTE_GROUP_ALLOCATOR_H_

#include <stddef.h>
#include <stdint.h>
#include "rings_note_group_batch.h"
#include "rings_midi_bulk_release.h"

namespace ric {
namespace rings_event {

static const size_t kGroupAllocatorVoices = 4u;

struct GroupVoice {
  uint16_t owner_id;
  uint8_t source;
  uint8_t note;
  uint8_t owned;
  uint8_t tail_active;
  uint16_t quiet_blocks;
};

struct GroupAllocatorState {
  uint8_t polyphony;
  GroupVoice voices[kGroupAllocatorVoices];
};

struct GroupAllocation {
  uint8_t count;
  uint8_t voices[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
};

inline bool GroupAllocatorInit(GroupAllocatorState* state,
                               uint8_t polyphony) {
  if (!state || (polyphony != 1u && polyphony != 2u && polyphony != 4u))
    return false;
  GroupAllocatorState pending = {};
  pending.polyphony = polyphony;
  *state = pending;
  return true;
}

inline bool GroupAllocatorValid(const GroupAllocatorState& state) {
  if (state.polyphony != 1u && state.polyphony != 2u &&
      state.polyphony != 4u) return false;
  for (size_t i = 0; i < kGroupAllocatorVoices; ++i) {
    const GroupVoice& voice = state.voices[i];
    if (voice.owned > 1u || voice.tail_active > 1u) return false;
    if (voice.owned && voice.quiet_blocks) return false;
    if (i >= state.polyphony) {
      if (voice.owned || voice.tail_active) return false;
      continue;
    }
    if (voice.owned && (!voice.tail_active || !voice.owner_id ||
        voice.source < RIC_RINGS_NOTE_SOURCE_MIDI ||
        voice.source > RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR ||
        voice.note > 127u)) return false;
    // MIDI and keyboard owner IDs encode physical input identity and have
    // fixed domains. Sequencer/ARP IDs are lane-local rolling identities.
    if (voice.owned && voice.source == RIC_RINGS_NOTE_SOURCE_MIDI &&
        voice.owner_id > 2048u) return false;
    if (voice.owned && voice.source == RIC_RINGS_NOTE_SOURCE_KEYBOARD &&
        voice.owner_id > 27u) return false;
    if (!voice.owned && (voice.owner_id || voice.source || voice.note))
      return false;
    // A logical owner represents one chord with unique pitches. Reject
    // externally corrupted state before a later OFF/RETRIGGER can ambiguously
    // resolve the same pitch to more than one voice.
    if (voice.owned) {
      for (size_t j = i + 1u; j < state.polyphony; ++j) {
        const GroupVoice& other = state.voices[j];
        if (other.owned && other.source == voice.source &&
            other.owner_id == voice.owner_id && other.note == voice.note)
          return false;
      }
    }
  }
  return true;
}

// Called only after the DSP-side tail detector confirms that this slot is
// drained. Ownership and tail state are deliberately independent.
inline bool GroupAllocatorMarkTailDrained(GroupAllocatorState* state,
                                          uint8_t voice_index) {
  if (!state || !GroupAllocatorValid(*state) ||
      voice_index >= state->polyphony ||
      state->voices[voice_index].owned) return false;
  state->voices[voice_index].tail_active = 0u;
  state->voices[voice_index].quiet_blocks = 0u;
  return true;
}

// Feed one complete block's measured per-voice peak into the allocator. A
// released slot becomes reusable only after the configured number of
// consecutive quiet blocks. This is deliberately a measurement-driven policy:
// no timeout can cut a resonator whose output is still above threshold.
// Returns true when the slot is free after this observation. A held voice is
// never drained by the meter; its quiet counter is reset instead.
inline bool GroupAllocatorObserveTail(GroupAllocatorState* state,
                                      uint8_t voice_index, uint32_t peak,
                                      uint32_t threshold,
                                      uint16_t quiet_blocks_required) {
  if (!state || !GroupAllocatorValid(*state) ||
      voice_index >= state->polyphony || !quiet_blocks_required) return false;
  GroupVoice& voice = state->voices[voice_index];
  if (!voice.tail_active) return true;
  if (voice.owned) {
    voice.quiet_blocks = 0u;
    return false;
  }
  if (peak > threshold) {
    voice.quiet_blocks = 0u;
    return false;
  }
  if (voice.quiet_blocks < quiet_blocks_required) ++voice.quiet_blocks;
  if (voice.quiet_blocks >= quiet_blocks_required) {
    voice.tail_active = 0u;
    voice.quiet_blocks = 0u;
    return true;
  }
  return false;
}

// Adapter for the renderer's native floating-point per-voice peak. Invalid
// measurements (NaN, infinity, or negative values) are treated as loud, so a
// broken meter can never prematurely release a resonator tail.
inline bool GroupAllocatorObserveTailFloat(GroupAllocatorState* state,
                                           uint8_t voice_index, float peak,
                                           float threshold,
                                           uint16_t quiet_blocks_required) {
  const float kFloatMax = 3.402823466e+38F;
  if (!(peak == peak) || !(threshold == threshold) || peak < 0.0f ||
      threshold < 0.0f || peak > kFloatMax || threshold > kFloatMax) {
    return GroupAllocatorObserveTail(state, voice_index, 1u, 0u,
                                     quiet_blocks_required);
  }
  return GroupAllocatorObserveTail(state, voice_index,
                                   peak > threshold ? 1u : 0u, 0u,
                                   quiet_blocks_required);
}

inline bool GroupAllocatorApplyGroup(GroupAllocatorState* state,
                                     const ric_rings_note_group_t& group,
                                     uint32_t block_samples,
                                     GroupAllocation* allocation) {
  if (!state || !allocation || !GroupAllocatorValid(*state) ||
      !ric_rings_note_group_valid(&group, block_samples)) return false;
  // Validate incoming physical owner IDs as well as saved allocator state.
  // GroupAllocatorValid() cannot check a new event before it is allocated.
  if ((group.source == RIC_RINGS_NOTE_SOURCE_MIDI &&
       group.owner_id > 2048u) ||
      (group.source == RIC_RINGS_NOTE_SOURCE_KEYBOARD &&
       group.owner_id > 27u)) return false;

  GroupAllocatorState pending = *state;
  GroupAllocation result = {};
  bool matched[RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {false, false, false, false};

  if (group.kind == RIC_RINGS_NOTE_ON) {
    // Owner IDs are stable within a source. A second NOTE_ON for the same
    // owner must be expressed as RETRIGGER, not a duplicate allocation.
    for (size_t i = 0; i < pending.polyphony; ++i) {
      const GroupVoice& voice = pending.voices[i];
      if (voice.owned && voice.source == group.source &&
          voice.owner_id == group.owner_id) return false;
    }

    // First prove the complete group fits. No slot is changed on failure.
    uint8_t free_slots[RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {};
    size_t free_count = 0;
    for (size_t i = 0; i < pending.polyphony; ++i) {
      const GroupVoice& voice = pending.voices[i];
      if (!voice.owned && !voice.tail_active &&
          free_count < group.note_count) {
        free_slots[free_count++] = static_cast<uint8_t>(i);
      }
    }
    if (free_count != group.note_count) return false;

    for (size_t n = 0; n < group.note_count; ++n) {
      GroupVoice& voice = pending.voices[free_slots[n]];
      voice.owner_id = group.owner_id;
      voice.source = group.source;
      voice.note = group.notes[n];
      voice.owned = 1u;
      voice.tail_active = 1u;
      voice.quiet_blocks = 0u;
      result.voices[n] = free_slots[n];
    }
    result.count = group.note_count;
  } else {
    // Require an exact owner-group cardinality match before resolving pitches.
    // Without this check a one-note OFF could partially release a chord.
    size_t owned_count = 0;
    for (size_t i = 0; i < pending.polyphony; ++i) {
      const GroupVoice& voice = pending.voices[i];
      if (voice.owned && voice.source == group.source &&
          voice.owner_id == group.owner_id) ++owned_count;
    }
    if (owned_count != group.note_count) return false;

    // OFF and RETRIGGER must resolve the entire saved owner/pitch set. This
    // prevents partial chord release or accidentally touching another source.
    for (size_t n = 0; n < group.note_count; ++n) {
      for (size_t i = 0; i < pending.polyphony; ++i) {
        const GroupVoice& voice = pending.voices[i];
        if (voice.owned && voice.source == group.source &&
            voice.owner_id == group.owner_id &&
            voice.note == group.notes[n]) {
          if (matched[n]) return false;
          matched[n] = true;
          result.voices[n] = static_cast<uint8_t>(i);
          break;
        }
      }
      if (!matched[n]) return false;
    }
    result.count = group.note_count;
    if (group.kind == RIC_RINGS_NOTE_OFF) {
      for (size_t n = 0; n < result.count; ++n) {
        GroupVoice& voice = pending.voices[result.voices[n]];
        voice.owned = 0u;
        voice.owner_id = 0u;
        voice.source = 0u;
        voice.note = 0u;
        // tail_active deliberately remains set until DSP confirms drain.
      }
    } else if (group.kind == RIC_RINGS_NOTE_RETRIGGER) {
      for (size_t n = 0; n < result.count; ++n)
      {
        pending.voices[result.voices[n]].tail_active = 1u;
        pending.voices[result.voices[n]].quiet_blocks = 0u;
      }
    } else {
      return false;
    }
  }

  *state = pending;
  *allocation = result;
  return true;
}

// Channel-scoped MIDI bulk release addresses the original MIDI source-note
// owner, not the expanded chord pitches. Release every tone belonging to each
// selected owner while retaining DSP tails. A local copy keeps rejection atomic.
inline bool GroupAllocatorReleaseMidiMask(
    GroupAllocatorState* state,
    const ric_rings_midi_bulk_release_t& event,
    uint32_t block_samples) {
  if (!state || !GroupAllocatorValid(*state) ||
      !ric_rings_midi_bulk_release_valid(&event, block_samples)) return false;

  GroupAllocatorState pending = *state;
  for (size_t i = 0; i < pending.polyphony; ++i) {
    GroupVoice& voice = pending.voices[i];
    if (!voice.owned || voice.source != RIC_RINGS_NOTE_SOURCE_MIDI)
      continue;
    const uint16_t owner_zero_based = static_cast<uint16_t>(voice.owner_id - 1u);
    const uint8_t owner_channel = static_cast<uint8_t>(owner_zero_based / 128u);
    const uint8_t source_note = static_cast<uint8_t>(owner_zero_based % 128u);
    if (owner_channel == event.channel &&
        ric_rings_midi_owner_mask_has(event.owners, source_note)) {
      voice.owned = 0u;
      voice.owner_id = 0u;
      voice.source = 0u;
      voice.note = 0u;
      voice.quiet_blocks = 0u;
      // The resonator remains unavailable until its measured tail drains.
    }
  }
  *state = pending;
  return true;
}

// Panic/project reset releases all logical owners but preserves DSP tails.
inline bool GroupAllocatorReleaseAll(GroupAllocatorState* state) {
  if (!state || !GroupAllocatorValid(*state)) return false;
  for (size_t i = 0; i < state->polyphony; ++i) {
    GroupVoice& voice = state->voices[i];
    voice.owned = 0u;
    voice.owner_id = 0u;
    voice.source = 0u;
    voice.note = 0u;
    voice.quiet_blocks = 0u;
  }
  return true;
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_NOTE_GROUP_ALLOCATOR_H_
