#!/usr/bin/env python3
"""Add a bounded single-voice Part pitch-event path for Rings String models."""
from pathlib import Path
import os

root = Path(__file__).resolve().parents[1]
rings = Path(os.environ.get("RINGS_DSP_ROOT", root / "third_party/eurorack/rings/dsp"))
part_h_path = rings / "part.h"
part_cc_path = rings / "part.cc"
header = part_h_path.read_text()
source = part_cc_path.read_text()

def once(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return text.replace(old, new, 1)

if "ProcessWithPitchEvents(" in header:
    raise SystemExit("Part pitch-event overlay already applied")

header = once(header, """struct StrumEvent {
  uint16_t sample_offset;
  uint8_t source_mask;  // bit 0 = T1, bit 1 = T2
};

""", """struct StrumEvent {
  uint16_t sample_offset;
  uint8_t source_mask;  // bit 0 = T1, bit 1 = T2
};

struct PitchEvent {
  uint16_t sample_offset;
  float note;
};

""", "PitchEvent type")

header = once(header, """  bool ProcessWithStrumEvents(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      const StrumEvent* events, size_t event_count);
""", """  bool ProcessWithStrumEvents(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      const StrumEvent* events, size_t event_count);
  // Sample-positioned pitch changes for the three String-based models.
  // Initially restricted to one voice; no Part/NoteFilter block splitting.
  bool ProcessWithPitchEvents(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      const PitchEvent* events, size_t event_count);
""", "Part public pitch-event API")

header = once(header, """      const StrumEvent* trigger_events,
      size_t trigger_event_count);
  void RenderFMVoice(""", """      const StrumEvent* trigger_events,
      size_t trigger_event_count,
      const PitchEvent* pitch_events,
      size_t pitch_event_count);
  void RenderFMVoice(""", "String renderer declaration")

header = once(header, """      const StrumEvent* trigger_events, size_t trigger_event_count);
  void RenderModalVoice(""", """      const StrumEvent* trigger_events, size_t trigger_event_count,
      const PitchEvent* pitch_events, size_t pitch_event_count);
  void RenderModalVoice(""", "ProcessInternal declaration")

source = once(source, """    const StrumEvent* trigger_events,
    size_t trigger_event_count) {
  // Compute number of strings and frequency.""", """    const StrumEvent* trigger_events,
    size_t trigger_event_count,
    const PitchEvent* pitch_events,
    size_t pitch_event_count) {
  // Compute number of strings and frequency.""", "String renderer definition")

source = once(source, """  int32_t num_strings = 1;
  float frequencies[kNumStrings];

  if (model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
      model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) {
    num_strings = 2 * kMaxPolyphony / polyphony_;
    float parameter = model_ == RESONATOR_MODEL_SYMPATHETIC_STRING
        ? patch.structure
        : 2.0f + performance_state.chord;""", """  int32_t num_strings = 1;
  float frequencies[kNumStrings];
  const bool sympathetic_model =
      model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
      model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED;
  const float sympathetic_parameter =
      model_ == RESONATOR_MODEL_SYMPATHETIC_STRING
          ? patch.structure : 2.0f + performance_state.chord;

  if (sympathetic_model) {
    num_strings = 2 * kMaxPolyphony / polyphony_;
    float parameter = sympathetic_parameter;""", "sympathetic parameter snapshot")

source = once(source, """    s.set_frequency(frequencies[string], glide);
    s.set_brightness(brightness);
    s.set_position(position);
    s.set_damping(damping + string_index * (0.95f - damping));
    s.Process(input, out_buffer_, aux_buffer_, size);""", """    s.set_frequency(frequencies[string], glide);
    s.set_brightness(brightness);
    s.set_position(position);
    s.set_damping(damping + string_index * (0.95f - damping));
    if (pitch_event_count) {
      String::FrequencyEvent frequency_events[kMaxBlockSize];
      for (size_t event_index = 0;
           event_index < pitch_event_count; ++event_index) {
        float event_frequencies[kNumStrings];
        if (sympathetic_model) {
          ComputeSympatheticStringsNotes(
              performance_state.tonic + performance_state.fm,
              performance_state.tonic + pitch_events[event_index].note +
                  performance_state.fm,
              sympathetic_parameter, event_frequencies, num_strings);
          for (int32_t event_string = 0;
               event_string < num_strings; ++event_string) {
            event_frequencies[event_string] =
                SemitonesToRatio(event_frequencies[event_string] - 69.0f) * a3;
          }
        } else {
          event_frequencies[0] = SemitonesToRatio(
              pitch_events[event_index].note + performance_state.tonic +
              performance_state.fm - 69.0f) * a3;
        }
        frequency_events[event_index].sample_offset =
            pitch_events[event_index].sample_offset;
        frequency_events[event_index].frequency =
            event_frequencies[string];
        frequency_events[event_index].glide = glide;
      }
      if (!s.ProcessWithFrequencyEvents(
              input, out_buffer_, aux_buffer_, size,
              frequency_events, pitch_event_count)) {
        fill(&out_buffer_[0], &out_buffer_[size], 0.0f);
        fill(&aux_buffer_[0], &aux_buffer_[size], 0.0f);
      }
    } else {
      s.Process(input, out_buffer_, aux_buffer_, size);
    }""", "String frequency-event dispatch")

source = once(source, """  }
}

const int32_t kPingPattern[] = {""", """  }
  if (pitch_event_count) {
    note_[voice] = pitch_events[pitch_event_count - 1].note;
  }
}

const int32_t kPingPattern[] = {""", "retain final pitch for next block")

source = once(source, """    const StrumEvent* trigger_events,
    size_t trigger_event_count) {""", """    const StrumEvent* trigger_events,
    size_t trigger_event_count,
    const PitchEvent* pitch_events,
    size_t pitch_event_count) {""", "ProcessInternal definition")

source = once(source, """  ProcessInternal(event_state, patch, in, out, aux, size,
                  events[0].sample_offset, second_offset,
                  events, event_count);""", """  ProcessInternal(event_state, patch, in, out, aux, size,
                  events[0].sample_offset, second_offset,
                  events, event_count, NULL, 0);""", "strum API ProcessInternal call")

source = once(source, """  ProcessInternal(performance_state, patch, in, out, aux, size, 0, size,
                  NULL, 0);""", """  ProcessInternal(performance_state, patch, in, out, aux, size, 0, size,
                  NULL, 0, NULL, 0);""", "legacy Process wrapper")

source = once(source, """      RenderStringVoice(
          voice, performance_state, patch, frequency, filter_cutoff, size,
          voice == active_voice_ ? trigger_events : NULL,
          voice == active_voice_ ? trigger_event_count : 0);""", """      RenderStringVoice(
          voice, performance_state, patch, frequency, filter_cutoff, size,
          voice == active_voice_ ? trigger_events : NULL,
          voice == active_voice_ ? trigger_event_count : 0,
          voice == active_voice_ ? pitch_events : NULL,
          voice == active_voice_ ? pitch_event_count : 0);""", "String pitch-event dispatch")

pitch_api = """bool Part::ProcessWithPitchEvents(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    const PitchEvent* events,
    size_t event_count) {
  if (!size || size > kMaxBlockSize || !events ||
      !event_count || event_count > kMaxBlockSize ||
      bypass_ || polyphony_ != 1 || performance_state.strum) {
    return false;
  }
  if (model_ != RESONATOR_MODEL_STRING &&
      model_ != RESONATOR_MODEL_SYMPATHETIC_STRING &&
      model_ != RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) {
    return false;
  }
  uint16_t previous_offset = 0;
  for (size_t i = 0; i < event_count; ++i) {
    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset) ||
        !(events[i].note >= 0.0f && events[i].note <= 127.0f) ||
        !std::isfinite(events[i].note)) {
      return false;
    }
    previous_offset = events[i].sample_offset;
  }
  ProcessInternal(performance_state, patch, in, out, aux, size,
                  0, size, NULL, 0, events, event_count);
  return true;
}

"""
source = once(source, """void Part::ProcessInternal(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    size_t modal_strum_offset,
    size_t modal_second_strum_offset,
    const StrumEvent* trigger_events,
    size_t trigger_event_count,
    const PitchEvent* pitch_events,
    size_t pitch_event_count) {""", pitch_api + """void Part::ProcessInternal(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    size_t modal_strum_offset,
    size_t modal_second_strum_offset,
    const StrumEvent* trigger_events,
    size_t trigger_event_count,
    const PitchEvent* pitch_events,
    size_t pitch_event_count) {""", "pitch API insertion")

part_h_path.write_text(header)
part_cc_path.write_text(source)
print("Applied single-voice sample-accurate pitch events to Rings String Part.")
