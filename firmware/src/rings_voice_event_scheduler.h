// SPDX-License-Identifier: GPL-3.0-only
// Shared voice-allocation timeline primitives for Rings offset-event rendering.
// Modal consumes these in the Part audio path; non-Modal polyphonic combined
// pitch/strum rendering is still gated pending per-voice DSP integration.
#ifndef RIC_RINGS_VOICE_EVENT_SCHEDULER_H_
#define RIC_RINGS_VOICE_EVENT_SCHEDULER_H_

#include <stddef.h>
#include <stdint.h>

namespace ric {
namespace rings_event {

static const size_t kMaxVoices = 4;
static const size_t kMaxEventsPerBlock = 2;

struct Event {
  uint16_t sample_offset;
  uint8_t source_mask;  // bit 0 = T1, bit 1 = T2
  float stable_note;
  float current_note;
};

struct State {
  uint8_t polyphony;
  uint8_t active_voice;
  uint8_t step_counter;
  float notes[kMaxVoices];
};

struct Transition {
  uint16_t sample_offset;
  uint8_t source_mask;
  uint8_t previous_voice;
  uint8_t active_voice;
  float stable_note;
  float current_note;
};

inline bool IsFinite(float value) {
  // C++11 freestanding-friendly finite check without pulling in <cmath>.
  return value == value && value <= 3.402823466e+38F &&
         value >= -3.402823466e+38F;
}

inline bool Init(State* state, uint8_t polyphony,
                 const float* initial_notes = NULL) {
  if (!state || polyphony == 0 || polyphony > kMaxVoices) return false;
  state->polyphony = polyphony;
  state->active_voice = 0;
  state->step_counter = 0;
  for (size_t i = 0; i < kMaxVoices; ++i) {
    state->notes[i] = initial_notes && i < polyphony ? initial_notes[i] : 0.0f;
  }
  return true;
}

inline bool ValidState(const State& state) {
  if (state.polyphony == 0 || state.polyphony > kMaxVoices ||
      state.active_voice >= state.polyphony || state.step_counter >= 8) {
    return false;
  }
  for (size_t i = 0; i < state.polyphony; ++i) {
    if (!IsFinite(state.notes[i])) return false;
  }
  return true;
}

inline void SetCurrentNote(State* state, float current_note) {
  state->notes[state->active_voice] = current_note;
}

inline void ApplyOne(State* state, const Event& event,
                     Transition* transition) {
  static const uint8_t kPingPattern[8] = {1, 0, 2, 1, 0, 2, 1, 0};
  const uint8_t previous = state->active_voice;
  state->notes[previous] = event.stable_note;

  if (state->polyphony > 1 && (state->polyphony & 1u)) {
    state->active_voice = kPingPattern[state->step_counter];
    state->step_counter = static_cast<uint8_t>((state->step_counter + 1u) & 7u);
  } else {
    state->active_voice = static_cast<uint8_t>(
        (state->active_voice + 1u) % state->polyphony);
  }
  state->notes[state->active_voice] = event.current_note;

  if (transition) {
    transition->sample_offset = event.sample_offset;
    transition->source_mask = event.source_mask;
    transition->previous_voice = previous;
    transition->active_voice = state->active_voice;
    transition->stable_note = event.stable_note;
    transition->current_note = event.current_note;
  }
}

// Validates the complete block before mutating state. Events must already be
// sorted and coincident T1/T2 sources must be merged into one source mask.
// With no events, the current note is assigned to the active voice exactly as
// in the legacy Part::Process block-start path.
// Returns the voice that owns the external input at one sample. The voice
// changes on the event sample itself, matching the transition's active voice.
// The initial owner is supplied separately because transitions describe only
// the changes within this block.
inline bool InputOwnerAtSample(uint8_t polyphony,
                               uint8_t initial_owner,
                               const Transition* transitions,
                               size_t transition_count,
                               size_t block_samples,
                               size_t sample,
                               uint8_t* owner) {
  if (!owner || polyphony == 0 || polyphony > kMaxVoices ||
      initial_owner >= polyphony || block_samples == 0 ||
      sample >= block_samples || (transition_count && !transitions) ||
      transition_count > kMaxEventsPerBlock) return false;
  uint8_t current = initial_owner;
  uint16_t previous_offset = 0;
  for (size_t i = 0; i < transition_count; ++i) {
    const Transition& transition = transitions[i];
    if (transition.sample_offset >= block_samples ||
        (i && transition.sample_offset <= previous_offset) ||
        transition.previous_voice >= polyphony ||
        transition.active_voice >= polyphony) return false;
    previous_offset = transition.sample_offset;
    if (sample >= transition.sample_offset) current = transition.active_voice;
    else break;
  }
  *owner = current;
  return true;
}

// A non-empty half-open interval during which one voice owns the external
// excitation input. Adjacent spans are intentionally retained even when the
// owner is unchanged: a single-voice retrigger is still an event boundary.
struct VoiceSpan {
  size_t begin_sample;
  size_t end_sample;
  uint8_t voice;
};

// Materialise the ownership timeline once so each voice renderer can consume
// contiguous spans without rescanning events per sample. The transition chain
// is checked against its previous owner, not merely range-checked. Outputs
// remain untouched on failure.
inline bool BuildVoiceSpans(uint8_t polyphony, uint8_t initial_owner,
                            const Transition* transitions,
                            size_t transition_count, size_t block_samples,
                            VoiceSpan* spans, size_t span_capacity,
                            size_t* span_count) {
  if (!span_count || !spans || polyphony == 0 ||
      polyphony > kMaxVoices || initial_owner >= polyphony ||
      block_samples == 0 || transition_count > kMaxEventsPerBlock ||
      (transition_count && !transitions) ||
      span_capacity < transition_count + 1u) {
    return false;
  }

  VoiceSpan pending[kMaxEventsPerBlock + 1u];
  size_t pending_count = 0;
  size_t begin = 0;
  uint8_t owner = initial_owner;
  uint16_t previous_offset = 0;
  for (size_t i = 0; i < transition_count; ++i) {
    const Transition& transition = transitions[i];
    if (transition.sample_offset >= block_samples ||
        (i && transition.sample_offset <= previous_offset) ||
        transition.source_mask == 0 ||
        (transition.source_mask & ~0x03u) != 0 ||
        transition.previous_voice != owner ||
        transition.previous_voice >= polyphony ||
        transition.active_voice >= polyphony) {
      return false;
    }
    previous_offset = transition.sample_offset;
    const size_t event_sample = transition.sample_offset;
    if (event_sample > begin) {
      pending[pending_count++] = VoiceSpan{begin, event_sample, owner};
    }
    owner = transition.active_voice;
    begin = event_sample;
  }
  if (begin < block_samples) {
    pending[pending_count++] = VoiceSpan{begin, block_samples, owner};
  }

  for (size_t i = 0; i < pending_count; ++i) spans[i] = pending[i];
  *span_count = pending_count;
  return true;
}

// Materialise one voice's external excitation into a reusable scratch buffer.
// The caller may reuse the same scratch buffer for each voice, keeping RAM
// bounded while every renderer still processes the complete block (and thus
// retains its independent filter/resonator tails). Validation is completed
// before output is touched.
inline bool BuildVoiceExcitation(uint8_t polyphony, const VoiceSpan* spans,
                                 size_t span_count, uint8_t voice,
                                 const float* input, float* output,
                                 size_t block_samples) {
  if (!spans || !input || !output || input == output ||
      polyphony == 0 || polyphony > kMaxVoices || voice >= polyphony ||
      block_samples == 0 || span_count == 0 ||
      span_count > kMaxEventsPerBlock + 1u) {
    return false;
  }
  size_t expected_begin = 0;
  for (size_t i = 0; i < span_count; ++i) {
    if (spans[i].begin_sample != expected_begin ||
        spans[i].end_sample <= spans[i].begin_sample ||
        spans[i].end_sample > block_samples || spans[i].voice >= polyphony) {
      return false;
    }
    expected_begin = spans[i].end_sample;
  }
  if (expected_begin != block_samples) return false;

  for (size_t sample = 0; sample < block_samples; ++sample) {
    output[sample] = 0.0f;
  }
  for (size_t i = 0; i < span_count; ++i) {
    if (spans[i].voice != voice) continue;
    for (size_t sample = spans[i].begin_sample;
         sample < spans[i].end_sample; ++sample) {
      output[sample] = input[sample];
    }
  }
  return true;
}

 
// Select the exact strum events that trigger one voice. Rings rotates the
// allocator before rendering the event sample, so the incoming voice owns the
// trigger. Validate the complete transition chain and capacity before writing
// either the event array or count.
inline bool BuildVoiceTriggerEvents(
    uint8_t polyphony, uint8_t initial_owner,
    const Transition* transitions, size_t transition_count,
    size_t block_samples, uint8_t voice, Event* events,
    size_t event_capacity, size_t* event_count) {
  if (!event_count || !events || polyphony == 0 ||
      polyphony > kMaxVoices || initial_owner >= polyphony ||
      voice >= polyphony || block_samples == 0 ||
      transition_count > kMaxEventsPerBlock ||
      (transition_count && !transitions)) {
    return false;
  }

  size_t required = 0;
  uint8_t owner = initial_owner;
  uint16_t previous_offset = 0;
  for (size_t i = 0; i < transition_count; ++i) {
    const Transition& transition = transitions[i];
    if (transition.sample_offset >= block_samples ||
        (i && transition.sample_offset <= previous_offset) ||
        transition.source_mask == 0 ||
        (transition.source_mask & ~0x03u) != 0 ||
        transition.previous_voice != owner ||
        transition.previous_voice >= polyphony ||
        transition.active_voice >= polyphony ||
        !IsFinite(transition.stable_note) ||
        !IsFinite(transition.current_note)) {
      return false;
    }
    previous_offset = transition.sample_offset;
    owner = transition.active_voice;
    if (owner == voice) ++required;
  }
  if (required > event_capacity) return false;

  size_t written = 0;
  for (size_t i = 0; i < transition_count; ++i) {
    const Transition& transition = transitions[i];
    if (transition.active_voice != voice) continue;
    events[written++] = Event{
        transition.sample_offset, transition.source_mask,
        transition.stable_note, transition.current_note};
  }
  *event_count = written;
  return true;
}

// Per-voice note changes accompany ownership spans. A transition writes the
// stable note to the outgoing voice, then the current note to the incoming
// voice. For one-voice retriggers both writes target the same voice and order
// is significant: current_note is the final value at that sample.
static const size_t kMaxNoteChangesPerVoice = 2u * kMaxEventsPerBlock;
struct VoiceNoteChange {
  size_t sample_offset;
  float note;
};
struct VoiceTimeline {
  VoiceSpan spans[kMaxEventsPerBlock + 1u];
  size_t span_count;
  VoiceNoteChange note_changes[kMaxVoices][kMaxNoteChangesPerVoice];
  size_t note_change_counts[kMaxVoices];
};

inline bool BuildVoiceTimeline(uint8_t polyphony, uint8_t initial_owner,
                               const Transition* transitions,
                               size_t transition_count, size_t block_samples,
                               VoiceTimeline* timeline) {
  if (!timeline || polyphony == 0 || polyphony > kMaxVoices ||
      initial_owner >= polyphony ||
      (transition_count && !transitions) ||
      transition_count > kMaxEventsPerBlock) return false;
  VoiceTimeline pending = {};
  if (!BuildVoiceSpans(polyphony, initial_owner, transitions,
                       transition_count, block_samples, pending.spans,
                       kMaxEventsPerBlock + 1u, &pending.span_count)) {
    return false;
  }
  for (size_t i = 0; i < transition_count; ++i) {
    const Transition& event = transitions[i];
    if (!IsFinite(event.stable_note) || !IsFinite(event.current_note) ||
        event.previous_voice >= polyphony || event.active_voice >= polyphony) {
      return false;
    }
    const uint8_t targets[2] = {event.previous_voice, event.active_voice};
    const float notes[2] = {event.stable_note, event.current_note};
    for (size_t write = 0; write < 2; ++write) {
      const uint8_t voice = targets[write];
      const size_t count = pending.note_change_counts[voice];
      if (count >= kMaxNoteChangesPerVoice) return false;
      pending.note_changes[voice][count] =
          VoiceNoteChange{event.sample_offset, notes[write]};
      pending.note_change_counts[voice] = count + 1u;
    }
  }
  *timeline = pending;
  return true;
}


struct VoiceFrequencyEvent {
  size_t sample_offset;
  float note;
};

// Resonator frequency-event processing requires strictly increasing offsets.
// A one-voice retrigger writes stable_note and current_note to the same voice
// at one sample; retain only the final write at that boundary.
inline bool BuildVoiceFrequencyEvents(
    const VoiceTimeline& timeline, uint8_t voice,
    VoiceFrequencyEvent* events, size_t event_capacity,
    size_t* event_count) {
  if (!event_count || !events || voice >= kMaxVoices ||
      timeline.note_change_counts[voice] > kMaxNoteChangesPerVoice) {
    return false;
  }
  VoiceFrequencyEvent pending[kMaxNoteChangesPerVoice];
  size_t count = 0;
  const size_t source_count = timeline.note_change_counts[voice];
  for (size_t i = 0; i < source_count; ++i) {
    const VoiceNoteChange& change = timeline.note_changes[voice][i];
    if (!IsFinite(change.note) ||
        (i && change.sample_offset < timeline.note_changes[voice][i - 1].sample_offset)) {
      return false;
    }
    if (count && pending[count - 1].sample_offset == change.sample_offset) {
      pending[count - 1].note = change.note;
    } else {
      pending[count++] = VoiceFrequencyEvent{change.sample_offset, change.note};
    }
  }
  if (count > event_capacity) return false;
  for (size_t i = 0; i < count; ++i) events[i] = pending[i];
  *event_count = count;
  return true;
}

inline bool ProcessBlock(State* state, float block_current_note,
                         const Event* events, size_t event_count,
                         size_t block_samples,
                         Transition* transitions) {
  if (!state || !ValidState(*state) || !IsFinite(block_current_note) ||
      event_count > kMaxEventsPerBlock || (event_count && !events) ||
      block_samples == 0) {
    return false;
  }

  uint16_t previous_offset = 0;
  for (size_t i = 0; i < event_count; ++i) {
    const Event& event = events[i];
    if (event.sample_offset >= block_samples ||
        (i && event.sample_offset <= previous_offset) ||
        event.source_mask == 0 || (event.source_mask & ~0x03u) != 0 ||
        !IsFinite(event.stable_note) || !IsFinite(event.current_note)) {
      return false;
    }
    previous_offset = event.sample_offset;
  }

  if (!event_count) {
    SetCurrentNote(state, block_current_note);
    return true;
  }

  for (size_t i = 0; i < event_count; ++i) {
    ApplyOne(state, events[i], transitions ? &transitions[i] : NULL);
  }
  return true;
}

}  // namespace rings_event
}  // namespace ric

#endif  // RIC_RINGS_VOICE_EVENT_SCHEDULER_H_
