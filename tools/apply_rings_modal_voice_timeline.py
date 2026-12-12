#!/usr/bin/env python3
"""Connect the Modal Part allocator to the shared sample-positioned voice timeline."""
from pathlib import Path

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

old = """  note_filter_.Process(
      performance_state.note,
      performance_state.strum);

  if (performance_state.strum) {
    note_[active_voice_] = note_filter_.stable_note();
    if (polyphony_ > 1 && polyphony_ & 1) {
      active_voice_ = kPingPattern[step_counter_ % 8];
      step_counter_ = (step_counter_ + 1) % 8;
    } else {
      active_voice_ = (active_voice_ + 1) % polyphony_;
    }
  }

  note_[active_voice_] = note_filter_.note();"""
new = """  // The note filter remains a single block-level operation. Modal trigger
  // events are then applied to the allocator/note state using the shared
  // sample-positioned timeline; rendering remains on the existing block path.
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
      timeline_events[event].sample_offset = trigger_events[event].sample_offset;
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
    if (timeline_valid) {
      active_voice_ = timeline_state.active_voice;
      step_counter_ = timeline_state.step_counter;
      for (int32_t voice = 0; voice < polyphony_; ++voice) {
        note_[voice] = timeline_state.notes[voice];
      }
    } else {
      // The public event API validates these inputs before ProcessInternal.
      // Retain the legacy allocator as a defensive fallback if state is ever
      // inconsistent, rather than partially applying a failed timeline.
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
if source.count(old) != 1:
    raise SystemExit("unexpected NoteFilter/allocator anchor count: " + source.count(old))
source = source.replace(old, new, 1)
PART_CC.write_text(source)
print("Connected Modal allocator/note state to BuildVoiceTimeline; NoteFilter remains once per block.")
