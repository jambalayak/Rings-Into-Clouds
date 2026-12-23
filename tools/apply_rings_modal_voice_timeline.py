#!/usr/bin/env python3
"""Connect the Modal Part allocator to the shared sample-positioned voice timeline."""
from pathlib import Path
import os
import re

ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get(
    "RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
PART_CC = RINGS_DSP / "part.cc"
source = PART_CC.read_text()

include = '#include "' + os.environ.get(
    "RINGS_SCHEDULER_HEADER", "../../../../firmware/src/rings_voice_event_scheduler.h") + '"\n'
if include not in source:
    anchor = '#include "rings/resources.h"\n'
    if source.count(anchor) != 1:
        raise SystemExit("unexpected Rings resources include anchor")
    source = source.replace(anchor, anchor + include, 1)
elif "BuildVoiceTimeline" in source:
    raise SystemExit("Modal voice timeline overlay already applied")

pattern = re.compile(
    r"note_filter_\.Process\(\s*"
    r"performance_state\.note,\s*"
    r"performance_state\.strum\);\s*"
    r".*?note_\[active_voice_\] = note_filter_\.note\(\);",
    re.S)
replacement = """  // Keep NoteFilter block-based and call it exactly once. Modal event
  // transitions update allocator/note state through the shared timeline.
  note_filter_.Process(
      performance_state.note,
      performance_state.strum);

  if (model_ == RESONATOR_MODEL_MODAL && trigger_event_count > 0) {
    ric::rings_event::State timeline_state = {};
    timeline_state.polyphony = static_cast<uint8_t>(polyphony_);
    timeline_state.active_voice = static_cast<uint8_t>(active_voice_);
    timeline_state.step_counter = static_cast<uint8_t>(step_counter_);
    for (int32_t voice = 0; voice < polyphony_; ++voice) {
      timeline_state.notes[voice] = note_[voice];
    }

    ric::rings_event::Event timeline_events[2] = {};
    ric::rings_event::Transition transitions[2] = {};
    for (size_t event = 0; event < trigger_event_count; ++event) {
      timeline_events[event].sample_offset =
          static_cast<uint16_t>(trigger_events[event].sample_offset);
      timeline_events[event].source_mask = trigger_events[event].source_mask;
      timeline_events[event].stable_note = note_filter_.stable_note();
      timeline_events[event].current_note = note_filter_.note();
    }

    ric::rings_event::VoiceTimeline voice_timeline = {};
    const uint8_t initial_voice = timeline_state.active_voice;
    const bool timeline_valid =
        ric::rings_event::ProcessBlock(
            &timeline_state, note_filter_.note(), timeline_events,
            trigger_event_count, size, transitions) &&
        ric::rings_event::BuildVoiceTimeline(
            timeline_state.polyphony, initial_voice, transitions,
            trigger_event_count, size, &voice_timeline);
    if (!timeline_valid) {
      if (performance_state.strum) {
        note_[active_voice_] = note_filter_.stable_note();
        if (polyphony_ > 1 && polyphony_ & 1) {
          active_voice_ = kPingPattern[step_counter_ % 8];
          step_counter_ = (step_counter_ + 1) % 8;
        } else {
          active_voice_ = (active_voice_ + 1) % polyphony_;
        }
      }
      note_[active_voice_] = note_filter_.note();
    } else {
      active_voice_ = timeline_state.active_voice;
      step_counter_ = timeline_state.step_counter;
      for (int32_t voice = 0; voice < polyphony_; ++voice) {
        note_[voice] = timeline_state.notes[voice];
      }
    }
  } else {
    if (performance_state.strum) {
      note_[active_voice_] = note_filter_.stable_note();
      if (polyphony_ > 1 && polyphony_ & 1) {
        active_voice_ = kPingPattern[step_counter_ % 8];
        step_counter_ = (step_counter_ + 1) % 8;
      } else {
        active_voice_ = (active_voice_ + 1) % polyphony_;
      }
    }
    note_[active_voice_] = note_filter_.note();
  }"""
updated,n=pattern.subn(replacement,source,count=1)
if n != 1:
    raise SystemExit("expected exactly one NoteFilter/allocator block; found " + str(n))
PART_CC.write_text(updated)
print("Connected Modal allocator/note state to BuildVoiceTimeline; NoteFilter remains once per block.")


# Carry normalized per-voice note changes through to the actual Modal Resonators.
# This runs after the allocator overlay, when the generated renderer is present.
PART_H = RINGS_DSP / "part.h"
header = PART_H.read_text()
source = PART_CC.read_text()

def once_text(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return text.replace(old, new, 1)

source = once_text(
    source,
    "  if (model_ == RESONATOR_MODEL_MODAL && trigger_event_count > 0) {",
    """  ric::rings_event::VoiceTimeline voice_timeline = {};
  ric::rings_event::Transition modal_transitions[2] = {};
  bool modal_timeline_valid = false;
  float modal_initial_frequency[kMaxPolyphony] = {};
  Resonator::FrequencyEvent
      modal_frequency_events[kMaxPolyphony]
                          [ric::rings_event::kMaxNoteChangesPerVoice] = {};
  size_t modal_frequency_event_counts[kMaxPolyphony] = {};
  for (int32_t voice = 0; voice < polyphony_; ++voice) {
    const float initial_note = note_[voice] +
        performance_state.tonic + performance_state.fm;
    modal_initial_frequency[voice] =
        SemitonesToRatio(initial_note - 69.0f) * a3;
  }

  if (model_ == RESONATOR_MODEL_MODAL && trigger_event_count > 0) {""",
    "outer Modal timeline storage")
source = once_text(
    source,
    "    ric::rings_event::Transition transitions[2] = {};",
    "",
    "local Modal transition storage")
source = once_text(
    source,
    "    ric::rings_event::VoiceTimeline voice_timeline = {};\n",
    "",
    "local Modal voice timeline")
source = once_text(
    source,
    "    const bool timeline_valid =\n",
    "    modal_timeline_valid =\n",
    "Modal timeline validity scope")
source = once_text(
    source,
    "            trigger_event_count, size, transitions) &&",
    "            trigger_event_count, size, modal_transitions) &&",
    "Modal transition processing")
source = once_text(
    source,
    "            trigger_event_count, size, &voice_timeline);",
    "            trigger_event_count, size, &voice_timeline);",
    "Modal timeline build")
source = once_text(
    source,
    "            timeline_state.polyphony, initial_voice, transitions,",
    "            timeline_state.polyphony, initial_voice, modal_transitions,",
    "Modal transition timeline build")
source = once_text(
    source,
    "    if (!timeline_valid) {",
    "    if (!modal_timeline_valid) {",
    "Modal timeline validity branch")
source = once_text(
    source,
    "      for (int32_t voice = 0; voice < polyphony_; ++voice) {\n        note_[voice] = timeline_state.notes[voice];\n      }\n",
    """      for (int32_t voice = 0; voice < polyphony_; ++voice) {
        note_[voice] = timeline_state.notes[voice];
      }
      for (int32_t voice = 0; voice < polyphony_; ++voice) {
        ric::rings_event::VoiceFrequencyEvent normalized[
            ric::rings_event::kMaxNoteChangesPerVoice] = {};
        size_t normalized_count = 0;
        if (!ric::rings_event::BuildVoiceFrequencyEvents(
                voice_timeline, static_cast<uint8_t>(voice), normalized,
                ric::rings_event::kMaxNoteChangesPerVoice,
                &normalized_count)) {
          modal_timeline_valid = false;
          break;
        }
        modal_frequency_event_counts[voice] = normalized_count;
        for (size_t event = 0; event < normalized_count; ++event) {
          const float event_note = normalized[event].note +
              performance_state.tonic + performance_state.fm;
          modal_frequency_events[voice][event].sample_offset =
              normalized[event].sample_offset;
          modal_frequency_events[voice][event].frequency =
              SemitonesToRatio(event_note - 69.0f) * a3;
          modal_frequency_events[voice][event].reset = 0u;
        }
      }
      if (!modal_timeline_valid) {
        for (int32_t voice = 0; voice < polyphony_; ++voice) {
          modal_frequency_event_counts[voice] = 0;
        }
      }
""",
    "build normalized per-voice Resonator frequency events")

header = once_text(
    header,
    "      float previous_frequency,\n      float previous_filter_cutoff);",
    """      float previous_frequency,
      float previous_filter_cutoff,
      const Resonator::FrequencyEvent* frequency_events,
      size_t frequency_event_count);""",
    "Modal renderer declaration")
source = once_text(
    source,
    "    float previous_frequency,\n    float previous_filter_cutoff) {",
    """    float previous_frequency,
    float previous_filter_cutoff,
    const Resonator::FrequencyEvent* frequency_events,
    size_t frequency_event_count) {""",
    "Modal renderer definition")
source = once_text(
    source,
    """  r.set_frequency(strum_offset > 0 ? previous_frequency : frequency);
  r.set_structure(patch.structure);
  r.set_brightness(patch.brightness * patch.brightness);
  r.set_position(patch.position);
  r.set_damping(patch.damping);
  if (strum_offset > 0) {
    r.ProcessWithFrequencyEvent(resonator_input_, out_buffer_, aux_buffer_,
                                size, strum_offset, frequency);
  } else {
    r.Process(resonator_input_, out_buffer_, aux_buffer_, size);
  }""",
    """  r.set_frequency((strum_offset > 0 || frequency_event_count)
                      ? previous_frequency : frequency);
  r.set_structure(patch.structure);
  r.set_brightness(patch.brightness * patch.brightness);
  r.set_position(patch.position);
  r.set_damping(patch.damping);
  if (frequency_event_count) {
    if (!r.ProcessWithFrequencyEvents(
            resonator_input_, out_buffer_, aux_buffer_, size,
            frequency_events, frequency_event_count)) {
      r.set_frequency(frequency);
      r.Process(resonator_input_, out_buffer_, aux_buffer_, size);
    }
  } else if (strum_offset > 0) {
    r.ProcessWithFrequencyEvent(resonator_input_, out_buffer_, aux_buffer_,
                                size, strum_offset, frequency);
  } else {
    r.Process(resonator_input_, out_buffer_, aux_buffer_, size);
  }""",
    "Modal multi-frequency Resonator dispatch")

source = once_text(
    source,
    """              modal_previous_frequency[voice],
              modal_previous_filter_cutoff[voice]);""",
    """              modal_initial_frequency[voice],
              modal_previous_filter_cutoff[voice],
              modal_timeline_valid && modal_frequency_event_counts[voice]
                  ? modal_frequency_events[voice] : NULL,
              modal_timeline_valid
                  ? modal_frequency_event_counts[voice] : 0);""",
    "delayed Modal frequency event call")
source = once_text(
    source,
    """              frequency, filter_cutoff);""",
    """              modal_timeline_valid ? modal_initial_frequency[voice] : frequency,
              filter_cutoff,
              modal_timeline_valid && modal_frequency_event_counts[voice]
                  ? modal_frequency_events[voice] : NULL,
              modal_timeline_valid
                  ? modal_frequency_event_counts[voice] : 0);""",
    "non-event-voice Modal frequency event call")
source = once_text(
    source,
    """            frequency, filter_cutoff);""",
    """            modal_timeline_valid ? modal_initial_frequency[voice] : frequency,
            filter_cutoff,
            modal_timeline_valid && modal_frequency_event_counts[voice]
                ? modal_frequency_events[voice] : NULL,
            modal_timeline_valid
                ? modal_frequency_event_counts[voice] : 0);""",
    "ordinary Modal frequency event call")

PART_H.write_text(header)
PART_CC.write_text(source)
print("Connected normalized per-voice Modal frequency events to Resonator::ProcessWithFrequencyEvents.")
