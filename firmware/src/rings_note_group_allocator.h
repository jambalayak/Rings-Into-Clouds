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
  uint32_t age;
};

struct GroupAllocatorState {
  uint8_t polyphony;
  uint32_t next_age;
  GroupVoice voices[kGroupAllocatorVoices];
};

struct GroupAllocation {
  uint8_t count;
  uint8_t voices[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
  // Lanes listed here were explicitly stolen and must be reset by the DSP
  // adapter before the new note is excited. This is never an implicit fade.
  uint8_t stolen_count;
  uint8_t stolen_voices[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
};

inline bool GroupAllocatorInit(GroupAllocatorState* state,
                               uint8_t polyphony) {
  if (!state || (polyphony != 1u && polyphony != 2u && polyphony != 4u))
    return false;
  GroupAllocatorState pending = {};
  pending.polyphony = polyphony;
  pending.next_age = 1u;
  *state = pending;
  return true;
}

inline bool GroupAllocatorValid(const GroupAllocatorState& state) {
  if (state.polyphony < 1u ||
      state.polyphony > kGroupAllocatorVoices || !state.next_age) return false;
  for (size_t i = 0; i < kGroupAllocatorVoices; ++i) {
    const GroupVoice& voice = state.voices[i];
    if (voice.owned > 1u || voice.tail_active > 1u) return false;
    if (voice.owned && (!voice.age || voice.quiet_blocks)) return false;
    if (!voice.tail_active && voice.quiet_blocks) return false;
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
    if (voice.tail_active && !voice.age) return false;
    if (!voice.owned && !voice.tail_active && voice.age) return false;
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
  state->voices[voice_index].age = 0u;
  return true;
}


// Host-side optional meter helper retained for focused allocator diagnostics.
// Production stream feedback uses GroupAllocatorMarkDspDrainedLanes instead.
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
    voice.age = 0u;
    return true;
  }
  return false;
}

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

// Prepared for the pitch-only group adapter. This helper does not enable
// producer group kind 4 or emit DSP commands. Only a uniquely owned,
// single-lane sequencer voice can be retuned; age, gate and tail are unchanged.
inline bool GroupAllocatorRetuneSequencerOwner(GroupAllocatorState* state,
                                                uint8_t source,
                                                uint16_t owner_id,
                                                uint8_t note,
                                                GroupAllocation* allocation) {
  if (!state || !allocation || !GroupAllocatorValid(*state) ||
      source != RIC_RINGS_NOTE_SOURCE_SEQUENCER || !owner_id || note > 127u)
    return false;
  size_t lane = state->polyphony;
  for (size_t i = 0; i < state->polyphony; ++i) {
    const GroupVoice& voice = state->voices[i];
    if (!voice.owned || voice.source != source || voice.owner_id != owner_id)
      continue;
    if (lane != state->polyphony) return false;  // ambiguous chord owner
    lane = i;
  }
  if (lane == state->polyphony) return false;  // stale or released owner
  GroupAllocation result = {};
  result.count = 1u;
  result.voices[0] = static_cast<uint8_t>(lane);
  state->voices[lane].note = note;
  *allocation = result;
  return true;
}

inline bool GroupAllocatorApplyGroup(GroupAllocatorState* state,
                                     const ric_rings_note_group_t& group,
                                     uint32_t block_samples,
                                     GroupAllocation* allocation) {
  if (!state || !allocation || !GroupAllocatorValid(*state) ||
      !ric_rings_note_group_valid(&group, block_samples)) return false;
  if (group.kind == RIC_RINGS_NOTE_PITCH)
    return GroupAllocatorRetuneSequencerOwner(state, group.source,
        group.owner_id, group.notes[0], allocation);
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

    // Prefer genuinely free lanes. If the complete chord does not fit,
    // deliberately steal the least-recently-triggered lane(s). Age is
    // monotonic within the bounded allocator lifetime; signed subtraction
    // keeps ordering well-defined across uint32 wraparound.
    uint8_t free_slots[RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {};
    size_t free_count = 0;
    bool selected[kGroupAllocatorVoices] = {false, false, false, false};
    for (size_t i = 0; i < pending.polyphony; ++i) {
      const GroupVoice& voice = pending.voices[i];
      if (!voice.owned && !voice.tail_active &&
          free_count < group.note_count) {
        free_slots[free_count++] = static_cast<uint8_t>(i);
        selected[i] = true;
      }
    }
    while (free_count < group.note_count) {
      size_t oldest = pending.polyphony;
      for (size_t i = 0; i < pending.polyphony; ++i) {
        if (selected[i]) continue;
        // Only released-but-ringing tails are stealable. A held owner is
        // never eligible, even though its DSP lane is active and has an age.
        // NOTE_OFF drops ownership, not occupancy.
        if (pending.voices[i].owned || !pending.voices[i].tail_active ||
            !pending.voices[i].age)
          continue;
        if (oldest == pending.polyphony ||
            static_cast<int32_t>(pending.voices[i].age -
                                 pending.voices[oldest].age) < 0)
          oldest = i;
      }
      if (oldest == pending.polyphony) return false;
      selected[oldest] = true;
      free_slots[free_count++] = static_cast<uint8_t>(oldest);
      result.stolen_voices[result.stolen_count++] =
          static_cast<uint8_t>(oldest);
    }

    for (size_t n = 0; n < group.note_count; ++n) {
      GroupVoice& voice = pending.voices[free_slots[n]];
      voice.owner_id = group.owner_id;
      voice.source = group.source;
      voice.note = group.notes[n];
      voice.owned = 1u;
      voice.tail_active = 1u;
      voice.quiet_blocks = 0u;
      voice.age = pending.next_age++;
      if (!pending.next_age) pending.next_age = 1u;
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
        // Keep the original age and tail state until DSP confirms drain.
      }
    } else if (group.kind == RIC_RINGS_NOTE_RETRIGGER) {
      for (size_t n = 0; n < result.count; ++n) {
        GroupVoice& voice = pending.voices[result.voices[n]];
        voice.tail_active = 1u;
        voice.quiet_blocks = 0u;
        voice.age = pending.next_age++;
        if (!pending.next_age) pending.next_age = 1u;
      }
    } else {
      return false;
    }
  }

  *state = pending;
  *allocation = result;
  return true;
}

// An explicit chord slide names the complete destination pitch set for an
// already held sequencer owner. This is an isolated allocation plan, not a
// new producer group encoding yet. Retained common notes emit no command;
// unmatched existing lanes are retuned in lane order; surplus old lanes
// release naturally, and surplus destination notes acquire new lanes.
// Each action addresses a different lane (at most four actions).
struct ChordSlideAction {
  uint8_t kind;  // producer note-group kind, not the native command encoding
  uint8_t voice;
  uint8_t note;
  uint8_t reset_before_note_on;
};
struct ChordSlideAllocation {
  uint8_t count;
  ChordSlideAction actions[kGroupAllocatorVoices];
};

inline bool GroupAllocatorSlideSequencerChord(
    GroupAllocatorState* state, uint8_t source, uint16_t owner_id,
    const uint8_t* notes, uint8_t note_count, ChordSlideAllocation* allocation) {
  if (!state || !allocation || !GroupAllocatorValid(*state) ||
      source != RIC_RINGS_NOTE_SOURCE_SEQUENCER || !owner_id ||
      !notes || !note_count || note_count > state->polyphony) return false;
  for (size_t n = 0; n < note_count; ++n) {
    if (notes[n] > 127u) return false;
    for (size_t j = 0; j < n; ++j)
      if (notes[j] == notes[n]) return false;
  }

  GroupAllocatorState pending = *state;
  ChordSlideAllocation result = {};
  uint8_t remaining_lanes[kGroupAllocatorVoices] = {};
  size_t remaining_count = 0u;
  bool matched[kGroupAllocatorVoices] = {};
  bool owner_found = false;
  // Match common pitches first, independent of destination chord ordering.
  for (size_t i = 0; i < pending.polyphony; ++i) {
    const GroupVoice& voice = pending.voices[i];
    if (!voice.owned || voice.source != source || voice.owner_id != owner_id)
      continue;
    owner_found = true;
    size_t n = 0u;
    while (n < note_count && notes[n] != voice.note) ++n;
    if (n < note_count)
      matched[n] = true;
    else
      remaining_lanes[remaining_count++] = static_cast<uint8_t>(i);
  }
  if (!owner_found) return false;

  // Pair unmatched held lanes with unmatched new pitches. This is a true
  // legato retune: preserve the resonator, age, gate and LFO state.
  size_t used = 0u;
  for (size_t n = 0; n < note_count && used < remaining_count; ++n) {
    if (matched[n]) continue;
    const uint8_t lane = remaining_lanes[used++];
    pending.voices[lane].note = notes[n];
    matched[n] = true;
    ChordSlideAction& action = result.actions[result.count++];
    action.kind = RIC_RINGS_NOTE_PITCH;
    action.voice = lane;
    action.note = notes[n];
    action.reset_before_note_on = 0u;
  }

  // If the chord shrinks, release only surplus lanes. No damping change or
  // tail reuse is implicit in a release; the DSP still owns the tail.
  for (; used < remaining_count; ++used) {
    const uint8_t lane = remaining_lanes[used];
    GroupVoice& voice = pending.voices[lane];
    ChordSlideAction& action = result.actions[result.count++];
    action.kind = RIC_RINGS_NOTE_OFF;
    action.voice = lane;
    action.note = voice.note;
    action.reset_before_note_on = 0u;
    voice.owned = 0u;
    voice.owner_id = 0u;
    voice.source = 0u;
    voice.note = 0u;
  }

  // Growth and shrink cannot both require surplus actions in one transition.
  // Prefer drained slots, then the oldest released tail exactly as NOTE_ON.
  // Never take an unrelated held owner under this isolated slide policy.
  for (size_t n = 0; n < note_count; ++n) {
    if (matched[n]) continue;
    size_t lane = pending.polyphony;
    for (size_t i = 0; i < pending.polyphony; ++i)
      if (!pending.voices[i].owned && !pending.voices[i].tail_active) {
        lane = i;
        break;
      }
    if (lane == pending.polyphony) {
      for (size_t i = 0; i < pending.polyphony; ++i) {
        const GroupVoice& voice = pending.voices[i];
        if (voice.owned || !voice.tail_active || !voice.age) continue;
        if (lane == pending.polyphony ||
            static_cast<int32_t>(voice.age - pending.voices[lane].age) < 0)
          lane = i;
      }
    }
    if (lane == pending.polyphony || result.count >= kGroupAllocatorVoices)
      return false;
    GroupVoice& voice = pending.voices[lane];
    const uint8_t reset = voice.tail_active;
    voice.owner_id = owner_id;
    voice.source = source;
    voice.note = notes[n];
    voice.owned = 1u;
    voice.tail_active = 1u;
    voice.quiet_blocks = 0u;
    voice.age = pending.next_age++;
    if (!pending.next_age) pending.next_age = 1u;
    ChordSlideAction& action = result.actions[result.count++];
    action.kind = RIC_RINGS_NOTE_ON;
    action.voice = static_cast<uint8_t>(lane);
    action.note = notes[n];
    action.reset_before_note_on = reset;
  }
  if (!GroupAllocatorValid(pending)) return false;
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
