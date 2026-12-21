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
  // Sample-positioned pitch changes for Modal and String-based models.
  // Initially restricted to one voice; no Part/NoteFilter block splitting.
  bool ProcessWithPitchEvents(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      const PitchEvent* events, size_t event_count);
  bool ProcessWithPitchAndStrumEvents(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      const PitchEvent* pitch_events, size_t pitch_event_count,
      const StrumEvent* strum_events, size_t strum_event_count);
""", "Part public pitch-event API")

header = once(header, """      const StrumEvent* trigger_events,
      size_t trigger_event_count);
  void RenderFMVoice(""", """      const StrumEvent* trigger_events,
      size_t trigger_event_count,
      const PitchEvent* pitch_events,
      size_t pitch_event_count);
  void RenderFMVoice(""", "String renderer declaration")

header = once(header, """  void RenderFMVoice(
      int32_t voice,
      const PerformanceState& performance_state,
      const Patch& patch,
      float frequency,
      float filter_cutoff,
      size_t size,
      const StrumEvent* trigger_events,
      size_t trigger_event_count);""", """  void RenderFMVoice(
      int32_t voice,
      const PerformanceState& performance_state,
      const Patch& patch,
      float frequency,
      float filter_cutoff,
      size_t size,
      const StrumEvent* trigger_events,
      size_t trigger_event_count,
      const PitchEvent* pitch_events,
      size_t pitch_event_count);""", "FMVoice pitch-event declaration")

header = once(header, """      const StrumEvent* trigger_events, size_t trigger_event_count);
  void RenderModalVoice(""", """      const StrumEvent* trigger_events, size_t trigger_event_count,
      const PitchEvent* pitch_events, size_t pitch_event_count);
  void RenderModalVoice(""", "ProcessInternal declaration")
header = once(header, """      const Resonator::FrequencyEvent* frequency_events,
      size_t frequency_event_count);""", """      const Resonator::FrequencyEvent* frequency_events,
      size_t frequency_event_count,
      const PitchEvent* pitch_events,
      size_t pitch_event_count);""", "Modal pitch-event renderer declaration")

source = once(source, """    const Resonator::FrequencyEvent* frequency_events,
    size_t frequency_event_count) {""", """    const Resonator::FrequencyEvent* frequency_events,
    size_t frequency_event_count,
    const PitchEvent* pitch_events,
    size_t pitch_event_count) {""", "Modal renderer definition")

source = once(source, """    const StrumEvent* trigger_events,
    size_t trigger_event_count) {
  FMVoice& v = fm_voice_[voice];""", """    const StrumEvent* trigger_events,
    size_t trigger_event_count,
    const PitchEvent* pitch_events,
    size_t pitch_event_count) {
  FMVoice& v = fm_voice_[voice];""", "FMVoice renderer definition")

source = once(source, """    const StrumEvent* trigger_events,
    size_t trigger_event_count) {
  // Compute number of strings and frequency.""", """    const StrumEvent* trigger_events,
    size_t trigger_event_count,
    const PitchEvent* pitch_events,
    size_t pitch_event_count) {
  // Compute number of strings and frequency.""", "String renderer definition")

source = once(source, """  if (frequency_event_count) {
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
  }""", """  if (pitch_event_count) {
    Resonator::FrequencyEvent pitch_frequency_events[
        ric::rings_event::kMaxNoteChangesPerVoice];
    for (size_t event = 0; event < pitch_event_count; ++event) {
      const float event_note = pitch_events[event].note +
          performance_state.tonic + performance_state.fm;
      pitch_frequency_events[event].sample_offset =
          pitch_events[event].sample_offset;
      pitch_frequency_events[event].frequency =
          SemitonesToRatio(event_note - 69.0f) * a3;
    }
    if (!r.ProcessWithFrequencyEvents(
            resonator_input_, out_buffer_, aux_buffer_, size,
            pitch_frequency_events, pitch_event_count)) {
      r.set_frequency(frequency);
      r.Process(resonator_input_, out_buffer_, aux_buffer_, size);
    }
  } else if (frequency_event_count) {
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
  }""", "Modal renderer pitch-event dispatch")

source = once(source, """  if (performance_state.internal_exciter &&
      voice == active_voice_ && trigger_event_count) {
    FMVoiceTriggerEvent events[2];
    for (size_t i = 0; i < trigger_event_count; ++i) {
      events[i].sample_offset = trigger_events[i].sample_offset;
    }
    v.ProcessWithTriggerEvents(
        resonator_input_, out_buffer_, aux_buffer_, size,
        events, trigger_event_count);
  } else {
    v.Process(resonator_input_, out_buffer_, aux_buffer_, size);
  }""", """  FMVoiceTriggerEvent trigger_cursor_events[2];
  size_t trigger_cursor_count = 0;
  if (performance_state.internal_exciter &&
      voice == active_voice_ && trigger_event_count) {
    for (size_t i = 0; i < trigger_event_count; ++i) {
      trigger_cursor_events[i].sample_offset = trigger_events[i].sample_offset;
    }
    trigger_cursor_count = trigger_event_count;
  }
  FMVoiceFrequencyEvent frequency_cursor_events[kMaxBlockSize];
  for (size_t i = 0; i < pitch_event_count; ++i) {
    const float event_note = pitch_events[i].note +
        performance_state.tonic + performance_state.fm;
    frequency_cursor_events[i].sample_offset = pitch_events[i].sample_offset;
    frequency_cursor_events[i].frequency =
        SemitonesToRatio(event_note - 69.0f) * a3;
    frequency_cursor_events[i].glide = 1.0f;
  }
  if (trigger_cursor_count || pitch_event_count) {
    const bool fm_event_ok = v.ProcessWithFrequencyAndTriggerEvents(
        resonator_input_, out_buffer_, aux_buffer_, size,
        trigger_cursor_count ? trigger_cursor_events : NULL,
        trigger_cursor_count,
        pitch_event_count ? frequency_cursor_events : NULL,
        pitch_event_count);
#ifdef TEST
    fprintf(stderr, "FM cursor ok=%u trigger=%u pitch=%u size=%u offset=%u freq=%.9g glide=%.9g\\n",
            static_cast<unsigned>(fm_event_ok),
            static_cast<unsigned>(trigger_cursor_count),
            static_cast<unsigned>(pitch_event_count),
            static_cast<unsigned>(size),
            pitch_event_count ? frequency_cursor_events[0].sample_offset : 0u,
            pitch_event_count ? frequency_cursor_events[0].frequency : 0.0f,
            pitch_event_count ? frequency_cursor_events[0].glide : 0.0f);
#endif
    if (!fm_event_ok) {
      v.Process(resonator_input_, out_buffer_, aux_buffer_, size);
    }
  } else {
    v.Process(resonator_input_, out_buffer_, aux_buffer_, size);
  }""", "FMVoice combined frequency/trigger dispatch")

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

source = once(source, """        events[i].sample_offset = trigger_events[i].sample_offset;
        events[i].frequency = frequency;
        events[i].cutoff = filter_cutoff * 8.0f;
        events[i].position = patch.position;""", """        float trigger_note = note_[voice];
        for (size_t pitch_index = 0;
             pitch_index < pitch_event_count; ++pitch_index) {
          if (pitch_events[pitch_index].sample_offset <=
              trigger_events[i].sample_offset) {
            trigger_note = pitch_events[pitch_index].note;
          } else {
            break;
          }
        }
        float trigger_frequency = SemitonesToRatio(
            trigger_note + performance_state.tonic + performance_state.fm -
            69.0f) * a3;
        float cutoff = patch.brightness * (2.0f - patch.brightness);
        float trigger_cutoff = min(
            trigger_frequency * SemitonesToRatio((cutoff - 0.5f) * 96.0f),
            0.499f);
        events[i].sample_offset = trigger_events[i].sample_offset;
        events[i].frequency = trigger_frequency;
        events[i].cutoff = trigger_cutoff * 8.0f;
        events[i].position = patch.position;""", "pitch-aware Plucker trigger events")

source = once(source, """  }
}

const int32_t kPingPattern[] = {""", """  }
  if (pitch_event_count) {
    note_[voice] = pitch_events[pitch_event_count - 1].note;
  }
}

const int32_t kPingPattern[] = {""", "retain final pitch for next block")

source = once(source, """    size_t modal_strum_offset,
    size_t modal_second_strum_offset,
    const StrumEvent* trigger_events,
    size_t trigger_event_count) {""", """    size_t modal_strum_offset,
    size_t modal_second_strum_offset,
    const StrumEvent* trigger_events,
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

source = once(source, """      RenderFMVoice(
          voice, performance_state, patch, frequency, filter_cutoff, size,
          voice == active_voice_ ? trigger_events : NULL,
          voice == active_voice_ ? trigger_event_count : 0);""", """      RenderFMVoice(
          voice, performance_state, patch, frequency, filter_cutoff, size,
          voice == active_voice_ ? trigger_events : NULL,
          voice == active_voice_ ? trigger_event_count : 0,
          voice == active_voice_ ? pitch_events : NULL,
          voice == active_voice_ ? pitch_event_count : 0);""", "FMVoice pitch-event dispatch")

pitch_api = """bool Part::ProcessWithPitchEvents(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    const PitchEvent* events,
    size_t event_count) {
  return ProcessWithPitchAndStrumEvents(
      performance_state, patch, in, out, aux, size,
      events, event_count, NULL, 0);
}

bool Part::ProcessWithPitchAndStrumEvents(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    const PitchEvent* pitch_events,
    size_t pitch_event_count,
    const StrumEvent* strum_events,
    size_t strum_event_count) {
  if (!size || size > kMaxBlockSize || bypass_ || polyphony_ != 1 ||
      performance_state.strum ||
      (!pitch_event_count && !strum_event_count) ||
      pitch_event_count > kMaxBlockSize || strum_event_count > 2u ||
      (pitch_event_count && !pitch_events) ||
      (strum_event_count && !strum_events)) {
    return false;
  }
  const bool string_model =
      model_ == RESONATOR_MODEL_STRING ||
      model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
      model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED ||
      model_ == RESONATOR_MODEL_FM_VOICE;
  const bool modal_pitch_only =
      model_ == RESONATOR_MODEL_MODAL && strum_event_count == 0u &&
      pitch_event_count <= ric::rings_event::kMaxNoteChangesPerVoice;
  if (!string_model && !modal_pitch_only) {
    return false;
  }
  uint16_t previous_pitch_offset = 0;
  for (size_t i = 0; i < pitch_event_count; ++i) {
    if (pitch_events[i].sample_offset >= size ||
        (i && pitch_events[i].sample_offset <= previous_pitch_offset) ||
        !(pitch_events[i].note >= 0.0f && pitch_events[i].note <= 127.0f)) {
      return false;
    }
    previous_pitch_offset = pitch_events[i].sample_offset;
  }
  uint16_t previous_strum_offset = 0;
  for (size_t i = 0; i < strum_event_count; ++i) {
    if (strum_events[i].sample_offset >= size ||
        !strum_events[i].source_mask ||
        (strum_events[i].source_mask & ~3u) ||
        (i && strum_events[i].sample_offset < previous_strum_offset)) {
      return false;
    }
    previous_strum_offset = strum_events[i].sample_offset;
  }
  ProcessInternal(performance_state, patch, in, out, aux, size,
                  0, size, strum_events, strum_event_count,
                  pitch_events, pitch_event_count);
  if (pitch_event_count) {
    note_[active_voice_] = pitch_events[pitch_event_count - 1u].note;
  }
  return true;
}

"""
marker = "void Part::ProcessInternal("
if marker not in source:
    raise SystemExit("Part::ProcessInternal definition marker missing")
source = source.replace(marker, pitch_api + marker, 1)

source = '#include <stdio.h>\n' + source
source = once(source, """  FMVoice& v = fm_voice_[voice];""", """#ifdef TEST
  fprintf(stderr, "FM Part voice=%d active=%d pitch_count=%u trigger_count=%u internal=%u note=%.9g frequency=%.9g in0=%.9g offset=%u\\n",
          voice, active_voice_, static_cast<unsigned>(pitch_event_count),
          static_cast<unsigned>(trigger_event_count),
          static_cast<unsigned>(performance_state.internal_exciter), note_[voice],
          frequency, resonator_input_[0],
          pitch_event_count ? pitch_events[0].sample_offset : 0u);
#endif
  FMVoice& v = fm_voice_[voice];""", "FMVoice pitch debug trace")

# Pass the scalar pitch timeline through all Modal renderer call sites.
old_modal_call_tail = "? modal_frequency_event_counts[voice] : 0);"
new_modal_call_tail = (
    "? modal_frequency_event_counts[voice] : 0,\n"
    "              pitch_events, pitch_event_count);")
if source.count(old_modal_call_tail) != 3:
    raise SystemExit("expected three Modal renderer call sites")
source = source.replace(old_modal_call_tail, new_modal_call_tail)

part_h_path.write_text(header)
part_cc_path.write_text(source)
print("Applied single-voice sample-accurate pitch events to Rings String Part.")
