#!/usr/bin/env python3
"""Connect the Modal Part allocator to the shared sample-positioned voice timeline."""
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
PART_CC = ROOT / "third_party/eurorack/rings/dsp/part.cc"
source = PART_CC.read_text()

include = '#include "../../../../firmware/src/rings_voice_event_scheduler.h"\n'
if include not in source:
    anchor = '#include "rings/resources.h"\n'
    if source.count(anchor) != 1:
        raise SystemExit("unexpected Rings resources include anchor")
    source = source.replace(anchor, anchor + include, 1)
elif "BuildVoiceTimeline" in source:
    raise SystemExit("Modal voice timeline overlay already applied")

pattern = re.compile(
    r"  note_filter_\\.Process\\(\\s*"
    r"performance_state\\.note,\\s*"
    r"performance_state\\.strum\\);\\s*"
    r"if \\(performance_state\\.strum\\) \\{.*?\\}\\s*"
    r"note_\\[active_voice_\\] = note_filter_\\.note\\(\\);",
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
      // The public event API validates offsets and source masks first. This
      // fallback keeps legacy behaviour if internal state is inconsistent.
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
