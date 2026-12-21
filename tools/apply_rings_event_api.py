#!/usr/bin/env python3
"""Apply the staged Rings strum-event API to the pinned host-test checkout."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get(
    "RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
PART_H = RINGS_DSP / "part.h"
PART_CC = RINGS_DSP / "part.cc"
RESONATOR_H = RINGS_DSP / "resonator.h"
RESONATOR_CC = RINGS_DSP / "resonator.cc"
header = PART_H.read_text()
implementation = PART_CC.read_text()
resonator_header = RESONATOR_H.read_text()
resonator_implementation = RESONATOR_CC.read_text()

if "struct StrumEvent" in header or "ProcessWithStrumEvents(" in implementation or "ProcessWithFrequencyEvent(" in resonator_implementation:
    raise SystemExit("Rings event API overlay appears to be already applied")

def once(source, old, new, label):
    if source.count(old) != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(source.count(old)))
    return source.replace(old, new, 1)

resonator_header = once(resonator_header, """  void Process(
      const float* in,
      float* out,
      float* aux,
      size_t size);
  """, """  void Process(
      const float* in,
      float* out,
      float* aux,
      size_t size);
  // Ordered frequency changes within one uninterrupted render. The
  // position interpolator and resonator filter state remain continuous.
  struct FrequencyEvent {
    size_t sample_offset;
    float frequency;
  };
  bool ProcessWithFrequencyEvents(
      const float* in, float* out, float* aux, size_t size,
      const FrequencyEvent* events, size_t event_count);
  bool ProcessWithFrequencyEvent(
      const float* in, float* out, float* aux, size_t size,
      size_t event_offset, float event_frequency);
  """, "resonator event declaration")

resonator_event = """bool Resonator::ProcessWithFrequencyEvents(
    const float* in, float* out, float* aux, size_t size,
    const FrequencyEvent* events, size_t event_count) {
  // Validate the entire timeline before touching resonator or output state.
  if (size == 0 || !events || event_count == 0) return false;
  size_t previous_offset = 0;
  for (size_t i = 0; i < event_count; ++i) {
    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset) ||
        !(events[i].frequency > 0.0f && events[i].frequency < 0.49f)) {
      return false;
    }
    previous_offset = events[i].sample_offset;
  }

  int32_t num_modes = ComputeFilters();
  size_t next_event = 0;
  ParameterInterpolator position(&previous_position_, position_, size);
  for (size_t sample = 0; sample < size; ++sample) {
    if (next_event < event_count &&
        sample == events[next_event].sample_offset) {
      frequency_ = events[next_event].frequency;
      // Recompute modal coefficients at the event boundary. Filter delay
      // elements and the full-block position interpolator remain continuous.
      num_modes = ComputeFilters();
      ++next_event;
    }

    CosineOscillator amplitudes;
    amplitudes.Init<COSINE_OSCILLATOR_APPROXIMATE>(position.Next());
    float input = in[sample] * 0.125f;
    float odd = 0.0f;
    float even = 0.0f;
    amplitudes.Start();
    for (int32_t i = 0; i < num_modes;) {
      odd += amplitudes.Next() * f_[i++].Process<FILTER_MODE_BAND_PASS>(input);
      even += amplitudes.Next() * f_[i++].Process<FILTER_MODE_BAND_PASS>(input);
    }
    out[sample] = odd;
    aux[sample] = even;
  }
  return true;
}

bool Resonator::ProcessWithFrequencyEvent(
    const float* in, float* out, float* aux, size_t size,
    size_t event_offset, float event_frequency) {
  const FrequencyEvent event = {event_offset, event_frequency};
  return ProcessWithFrequencyEvents(in, out, aux, size, &event, 1);
}

"""
resonator_implementation = once(
  resonator_implementation, "\n}  // namespace rings",
  "\n" + resonator_event + "}  // namespace rings",
  "resonator event implementation")

header = once(header, "  void Init(uint16_t* reverb_buffer);", """  void Init(uint16_t* reverb_buffer);
#ifdef TEST
  void HostCopySympatheticFeedback(int32_t voice, float* destination,
                                   size_t size) const {
    for (size_t i = 0; i < size; ++i) {
      destination[i] = sympathetic_resonator_input_[voice][i];
    }
  }
#endif""", "public lane feedback test accessor")

// One source or a coincident T1|T2 pair at a sample position.
struct StrumEvent {
  uint16_t sample_offset;
  uint8_t source_mask;  // bit 0 = T1, bit 1 = T2
};

""", "namespace")
header = once(header, "  inline bool bypass() const { return bypass_; }\n", """  // Additive host API. One non-zero Modal event supports polyphony 1-4; two events support polyphony 1 only.
  bool ProcessWithStrumEvents(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      const StrumEvent* events, size_t event_count);
#ifdef TEST
  void HostCopyVoiceDiagnostics(int32_t voice, float* input, float* filtered,
                                float* voice_out, float* voice_aux,
                                size_t size) const {
    for (size_t i = 0; i < size; ++i) {
      input[i] = host_voice_input_[voice][i];
      filtered[i] = host_voice_filtered_[voice][i];
      voice_out[i] = host_voice_out_[voice][i];
      voice_aux[i] = host_voice_aux_[voice][i];
    }
  }
  int HostPreviousActiveVoice(int32_t voice) const;
  int HostAfterNoteActiveVoice(int32_t voice) const;
  int HostAfterScheduleActiveVoice(int32_t voice) const;
  int HostAfterScheduleDiagnosticsActiveVoice(int32_t voice) const;
  int HostBeforeOutputClearActiveVoice(int32_t voice) const;
  int HostAfterOutputClearActiveVoice(int32_t voice) const;
  int HostAfterAuxClearActiveVoice(int32_t voice) const;
  int HostPreConfigureActiveVoice(int32_t voice) const;
  int HostLoopStartActiveVoice(int32_t voice) const;
  int HostVoiceStrumFlag(int32_t voice) const;
  int HostVoiceRenderActiveVoice(int32_t voice) const;
  int HostModalRendererIsActive(int32_t voice) const;
  void HostVoiceEventTrace(int32_t voice, size_t* process_offset,
                           size_t* render_offset, int* event_voice,
                           int* active_voice) const;
#endif
  inline bool bypass() const { return bypass_; }
""", "public API")
header = once(header, """      float filter_cutoff,
      size_t size);
  void RenderStringVoice(""", """      float filter_cutoff,
      size_t size,
      size_t strum_offset,
      size_t second_strum_offset,
      float previous_frequency,
      float previous_filter_cutoff);
  void RenderStringVoice(""", "modal declaration")
header = once(header, """  void ConfigureResonators();
  void RenderModalVoice(""", """  void ConfigureResonators();
  void ProcessInternal(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      size_t modal_strum_offset, size_t modal_second_strum_offset);
  void RenderModalVoice(""", "internal declaration")

implementation = once(implementation, """    float filter_cutoff,
    size_t size) {
  // Internal exciter is a pulse, pre-filter.""", """    float filter_cutoff,
    size_t size,
    size_t strum_offset,
    size_t second_strum_offset,
    float previous_frequency,
    float previous_filter_cutoff) {
#ifdef TEST
  host_render_offset[voice] = strum_offset;
  host_modal_renderer_active_voice[voice] = active_voice_;
  host_modal_renderer_is_active[voice] = voice == active_voice_ ? 1 : 0;
#endif
  // Internal exciter is a pulse, pre-filter.""", "modal definition")
implementation = once(implementation, "resonator_input_[0] += 0.25f * SemitonesToRatio(", "resonator_input_[strum_offset] += 0.25f * SemitonesToRatio(", "modal impulse index")
implementation = once(implementation, """    resonator_input_[strum_offset] += 0.25f * SemitonesToRatio(
        filter_cutoff * filter_cutoff * 24.0f) / filter_cutoff;
  }""", """    resonator_input_[strum_offset] += 0.25f * SemitonesToRatio(
        filter_cutoff * filter_cutoff * 24.0f) / filter_cutoff;
    if (second_strum_offset < size) {
      resonator_input_[second_strum_offset] +=
          0.25f * SemitonesToRatio(
              filter_cutoff * filter_cutoff * 24.0f) / filter_cutoff;
    }
  }""", "second Modal impulse")
implementation = once(implementation, """  // Internal exciter is a pulse, pre-filter.
  if (performance_state.internal_exciter &&
      voice == active_voice_ &&
      performance_state.strum) {""", """  // Internal exciter is a pulse, pre-filter.
  if (performance_state.internal_exciter &&
      performance_state.strum) {""", "scope Modal impulse to per-voice strum state")
implementation = once(implementation, """  // Process through filter.
  excitation_filter_[voice].Process<FILTER_MODE_LOW_PASS>(
      resonator_input_, resonator_input_, size);

  Resonator& r = resonator_[voice];
  r.set_frequency(frequency);
  r.set_structure(patch.structure);
  r.set_brightness(patch.brightness * patch.brightness);
  r.set_position(patch.position);
  r.set_damping(patch.damping);
  r.Process(resonator_input_, out_buffer_, aux_buffer_, size);""", """  // Snapshot the voice's pre-filter input and filter output before mixing.
#ifdef TEST
  for (size_t i = 0; i < size; ++i) host_voice_input_[voice][i] = resonator_input_[i];
#endif
  const float filter_q = performance_state.internal_exciter ? 1.5f : 0.8f;
  if (strum_offset > 0) {
    excitation_filter_[voice].set_f_q<FREQUENCY_DIRTY>(previous_filter_cutoff, filter_q);
    excitation_filter_[voice].Process<FILTER_MODE_LOW_PASS>(
        resonator_input_, resonator_input_, strum_offset);
    excitation_filter_[voice].set_f_q<FREQUENCY_DIRTY>(filter_cutoff, filter_q);
    excitation_filter_[voice].Process<FILTER_MODE_LOW_PASS>(
        resonator_input_ + strum_offset, resonator_input_ + strum_offset,
        size - strum_offset);
  } else {
    excitation_filter_[voice].Process<FILTER_MODE_LOW_PASS>(
        resonator_input_, resonator_input_, size);
  }
#ifdef TEST
  for (size_t i = 0; i < size; ++i) host_voice_filtered_[voice][i] = resonator_input_[i];
#endif

  Resonator& r = resonator_[voice];
  r.set_frequency(strum_offset > 0 ? previous_frequency : frequency);
  r.set_structure(patch.structure);
  r.set_brightness(patch.brightness * patch.brightness);
  r.set_position(patch.position);
  r.set_damping(patch.damping);
  if (strum_offset > 0) {
    r.ProcessWithFrequencyEvent(resonator_input_, out_buffer_, aux_buffer_,
                                size, strum_offset, frequency);
  } else {
    r.Process(resonator_input_, out_buffer_, aux_buffer_, size);
  }
#ifdef TEST
  for (size_t i = 0; i < size; ++i) {
    host_voice_out_[voice][i] = out_buffer_[i];
    host_voice_aux_[voice][i] = aux_buffer_[i];
  }
#endif
""", "Modal continuous filter/frequency event")

implementation = once(implementation, """void Part::Process(
    const PerformanceState& performance_state,""", """void Part::ProcessInternal(
    const PerformanceState& performance_state,""", "process definition")
implementation = once(implementation, """    float* aux,
    size_t size) {

  // Copy inputs to outputs when bypass mode is enabled.""", """    float* aux,
    size_t size,
    size_t modal_strum_offset,
    size_t modal_second_strum_offset) {

  // Copy inputs to outputs when bypass mode is enabled.""", "internal process signature")
implementation = once(implementation, """  // Copy inputs to outputs when bypass mode is enabled.""", """  // Copy inputs to outputs when bypass mode is enabled.""", "allocator entry capture");

implementation = once(implementation, """  ConfigureResonators();""", """#ifdef TEST
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_pre_configure_active_voice[trace_voice] = active_voice_;
  }
#endif
  ConfigureResonators();""", "allocator before/after ConfigureResonators capture");

implementation = once(implementation, """    if (voice == active_voice_) {
      copy(&in[0], &in[size], &resonator_input_[0]);
    } else {
      fill(&resonator_input_[0], &resonator_input_[size], 0.0f);
    }""", """if (modal_timeline_valid) {
      // The shared timeline is the single source of truth for input
      // ownership. Spans are half-open and disjoint, including same-voice
      // retriggers, so every input sample is copied at most once per voice.
      fill(&resonator_input_[0], &resonator_input_[size], 0.0f);
      for (size_t span_index = 0;
           span_index < voice_timeline.span_count; ++span_index) {
        const ric::rings_event::VoiceSpan& span =
            voice_timeline.spans[span_index];
        if (span.voice == voice) {
          copy(&in[span.begin_sample], &in[span.end_sample],
               &resonator_input_[span.begin_sample]);
        }
      }
    } else if (modal_delayed_event && polyphony_ > 1 &&
               voice == modal_previous_voice) {
      copy(&in[0], &in[modal_strum_offset], &resonator_input_[0]);
      fill(&resonator_input_[modal_strum_offset],
           &resonator_input_[size], 0.0f);
    } else if (modal_delayed_event && polyphony_ > 1 &&
               voice == modal_event_new_voice) {
      fill(&resonator_input_[0],
           &resonator_input_[modal_strum_offset], 0.0f);
      copy(&in[modal_strum_offset], &in[size],
           &resonator_input_[modal_strum_offset]);
    } else if (voice == active_voice_ && !modal_delayed_event) {
      copy(&in[0], &in[size], &resonator_input_[0]);
    } else if (modal_delayed_event && polyphony_ == 1) {
      copy(&in[0], &in[size], &resonator_input_[0]);
    } else {
      fill(&resonator_input_[0], &resonator_input_[size], 0.0f);
    }""", "split Modal input ownership")
modal_call = """      RenderModalVoice(
          voice, performance_state, patch, frequency, filter_cutoff, size);"""
if implementation.count(modal_call) != 1:
    raise SystemExit("unexpected Modal render call count")
implementation = implementation.replace(
    modal_call,
    """#ifdef TEST
#endif
      PerformanceState voice_performance_state = performance_state;
      if (modal_delayed_event) {
        // Scope the excitation edge to the newly allocated voice. Do not
        // consult active_voice_ again inside the per-voice renderer.
        voice_performance_state.strum =
            performance_state.strum && voice == modal_event_new_voice;
#ifdef TEST
        host_voice_strum_flag[voice] = voice_performance_state.strum ? 1 : 0;
        host_voice_render_active[voice] = active_voice_;
#endif
        if (modal_event_voice[voice]) {
          RenderModalVoice(
              voice, voice_performance_state, patch, frequency, filter_cutoff,
              size, modal_strum_offset, modal_second_strum_offset,
              modal_previous_frequency[voice],
              modal_previous_filter_cutoff[voice]);
        } else {
          RenderModalVoice(
              voice, voice_performance_state, patch, frequency, filter_cutoff,
              size, 0, modal_second_strum_offset,
              frequency, filter_cutoff);
        }
      } else {
        voice_performance_state.strum =
            performance_state.strum && voice == active_voice_;
#ifdef TEST
        host_voice_strum_flag[voice] = voice_performance_state.strum ? 1 : 0;
        host_voice_render_active[voice] = active_voice_;
#endif
        RenderModalVoice(
            voice, voice_performance_state, patch, frequency, filter_cutoff,
            size, 0, modal_second_strum_offset,
            frequency, filter_cutoff);
      }
#ifdef TEST
#endif
      """, 1)

event_api = """bool Part::ProcessWithStrumEvents(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    const StrumEvent* events,
    size_t event_count) {
  // Validate the complete request before touching any DSP state.
  if (event_count > 2 || (event_count && !events)) return false;
  if (!event_count) {
    Process(performance_state, patch, in, out, aux, size);
    return true;
  }
  uint16_t previous_offset = 0;
  for (size_t i = 0; i < event_count; ++i) {
    const StrumEvent& event = events[i];
    if (event.sample_offset >= size || event.source_mask == 0 ||
        (event.source_mask & ~0x03u) != 0 ||
        (i && event.sample_offset <= previous_offset)) return false;
    previous_offset = event.sample_offset;
  }
  if (event_count == 2 &&
      (model_ != RESONATOR_MODEL_MODAL || polyphony_ != 1)) return false;
  if (events[0].sample_offset != 0 &&
      (model_ != RESONATOR_MODEL_MODAL ||
       (polyphony_ < 1 || polyphony_ > 4))) return false;
  const size_t second_offset =
      event_count == 2 ? events[1].sample_offset : size;
  PerformanceState event_state = performance_state;
  event_state.strum = true;
  ProcessInternal(event_state, patch, in, out, aux, size,
                  events[0].sample_offset, second_offset);
  return true;
}

"""
implementation = once(implementation, "void Part::ProcessInternal(\n", event_api + "void Part::ProcessInternal(\n", "event API insertion")
implementation = once(implementation, """  note_filter_.Process(
      performance_state.note,
      performance_state.strum);""", """  const bool modal_delayed_event =
      model_ == RESONATOR_MODEL_MODAL && modal_strum_offset > 0;
#ifdef TEST
  // Diagnostics describe this render only. Voices not visited by the
  // renderer must read as silent rather than retaining a prior block.
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    fill(&host_voice_input_[trace_voice][0],
         &host_voice_input_[trace_voice][size], 0.0f);
    fill(&host_voice_filtered_[trace_voice][0],
         &host_voice_filtered_[trace_voice][size], 0.0f);
    fill(&host_voice_out_[trace_voice][0],
         &host_voice_out_[trace_voice][size], 0.0f);
    fill(&host_voice_aux_[trace_voice][0],
         &host_voice_aux_[trace_voice][size], 0.0f);
  }
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_process_offset[trace_voice] = modal_strum_offset;
    host_event_voice_flag[trace_voice] = 0;
    host_active_voice[trace_voice] = active_voice_;
  }
#endif
  const int32_t modal_previous_voice = active_voice_;
#ifdef TEST
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_previous_active_voice[trace_voice] = modal_previous_voice;
  }
#endif
  int32_t modal_event_new_voice = active_voice_;
  bool modal_event_voice[kMaxPolyphony] = {};
  float modal_previous_frequency[kMaxPolyphony] = {};
  float modal_previous_filter_cutoff[kMaxPolyphony] = {};

  if (modal_delayed_event) {
    const float cutoff = patch.brightness * (2.0f - patch.brightness);
    for (int32_t voice = 0; voice < polyphony_; ++voice) {
      const float previous_note = note_[voice] +
          performance_state.tonic + performance_state.fm;
      const float previous_frequency =
          SemitonesToRatio(previous_note - 69.0f) * a3;
      const float range = performance_state.internal_exciter
          ? previous_frequency * SemitonesToRatio((cutoff - 0.5f) * 96.0f)
          : 0.4f * SemitonesToRatio((cutoff - 1.0f) * 108.0f);
      modal_previous_frequency[voice] = previous_frequency;
      modal_previous_filter_cutoff[voice] = min(
          voice == modal_previous_voice ? range : (10.0f / kSampleRate),
          0.499f);
    }
  }

  note_filter_.Process(
      performance_state.note,
      performance_state.strum);""", "capture and prepare Modal event voices")

implementation = once(implementation, """  note_[active_voice_] = note_filter_.note();""", """  note_[active_voice_] = note_filter_.note();
#ifdef TEST
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_after_note_active_voice[trace_voice] = active_voice_;
  }
#endif

  if (modal_delayed_event && performance_state.strum) {
    modal_event_new_voice = active_voice_;
    modal_event_voice[modal_previous_voice] = true;
    modal_event_voice[modal_event_new_voice] = true;
  }
#ifdef TEST
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_after_schedule_active_voice[trace_voice] = active_voice_;
  }
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_event_voice_flag[trace_voice] = modal_event_voice[trace_voice] ? 1 : 0;
    host_active_voice[trace_voice] = active_voice_;
  }
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_after_schedule_diagnostics_active_voice[trace_voice] = active_voice_;
  }
#endif""", "capture allocator after original Rings rotation")

implementation = once(implementation, """  fill(&out[0], &out[size], 0.0f);
  fill(&aux[0], &aux[size], 0.0f);""", """#ifdef TEST
#endif
#ifdef TEST
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_before_output_clear_active_voice[trace_voice] = active_voice_;
  }
#endif
  fill(&out[0], &out[size], 0.0f);
#ifdef TEST
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_after_output_clear_active_voice[trace_voice] = active_voice_;
  }
#endif
  fill(&aux[0], &aux[size], 0.0f);
#ifdef TEST
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_after_aux_clear_active_voice[trace_voice] = active_voice_;
    host_loop_start_active_voice[trace_voice] = active_voice_;
  }
#endif""", "exact ProcessInternal buffer-clear and loop-entry checkpoints");

implementation = once(implementation, """void Part::RenderModalVoice(""", """#ifdef TEST
static size_t host_process_offset[kMaxPolyphony] = {};
static size_t host_render_offset[kMaxPolyphony] = {};
static int host_event_voice_flag[kMaxPolyphony] = {};
static int host_active_voice[kMaxPolyphony] = {};
static int host_previous_active_voice[kMaxPolyphony] = {};
static int host_after_note_active_voice[kMaxPolyphony] = {};
static int host_after_schedule_active_voice[kMaxPolyphony] = {};
static int host_after_schedule_diagnostics_active_voice[kMaxPolyphony] = {};
static int host_before_output_clear_active_voice[kMaxPolyphony] = {};
static int host_after_output_clear_active_voice[kMaxPolyphony] = {};
static int host_after_aux_clear_active_voice[kMaxPolyphony] = {};
static int host_pre_configure_active_voice[kMaxPolyphony] = {};
static int host_loop_start_active_voice[kMaxPolyphony] = {};
static int host_voice_strum_flag[kMaxPolyphony] = {};
static int host_voice_render_active[kMaxPolyphony] = {};
static int host_modal_renderer_active_voice[kMaxPolyphony] = {};
static int host_modal_renderer_is_active[kMaxPolyphony] = {};
#endif

void Part::RenderModalVoice(""", "host diagnostic globals before all render methods")

implementation = once(implementation, "/* static */\nfloat Part::model_gains_[]", """#ifdef TEST

int Part::HostPreviousActiveVoice(int32_t voice) const {
  return host_previous_active_voice[voice];
}

int Part::HostAfterNoteActiveVoice(int32_t voice) const {
  return host_after_note_active_voice[voice];
}

int Part::HostAfterScheduleActiveVoice(int32_t voice) const {
  return host_after_schedule_active_voice[voice];
}

int Part::HostAfterScheduleDiagnosticsActiveVoice(int32_t voice) const {
  return host_after_schedule_diagnostics_active_voice[voice];
}

int Part::HostBeforeOutputClearActiveVoice(int32_t voice) const {
  return host_before_output_clear_active_voice[voice];
}

int Part::HostAfterOutputClearActiveVoice(int32_t voice) const {
  return host_after_output_clear_active_voice[voice];
}

int Part::HostAfterAuxClearActiveVoice(int32_t voice) const {
  return host_after_aux_clear_active_voice[voice];
}

int Part::HostPreConfigureActiveVoice(int32_t voice) const {
  return host_pre_configure_active_voice[voice];
}

int Part::HostLoopStartActiveVoice(int32_t voice) const {
  return host_loop_start_active_voice[voice];
}

int Part::HostVoiceStrumFlag(int32_t voice) const {
  return host_voice_strum_flag[voice];
}

int Part::HostVoiceRenderActiveVoice(int32_t voice) const {
  return host_voice_render_active[voice];
}

int Part::HostModalRendererIsActive(int32_t voice) const {
  return host_modal_renderer_is_active[voice];
}

void Part::HostVoiceEventTrace(
    int32_t voice, size_t* process_offset, size_t* render_offset,
    int* event_voice, int* active_voice) const {
  *process_offset = host_process_offset[voice];
  *render_offset = host_render_offset[voice];
  *event_voice = host_event_voice_flag[voice];
  *active_voice = host_active_voice[voice];
}
#endif

/* static */
float Part::model_gains_[]""", "host diagnostic accessor")

legacy_wrapper = """void Part::Process(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size) {
  ProcessInternal(performance_state, patch, in, out, aux, size, 0, size);
}

"""
implementation = once(implementation, "/* static */\nfloat Part::model_gains_[]", legacy_wrapper + "/* static */\nfloat Part::model_gains_[]", "legacy wrapper insertion")

header = once(header, "  DISALLOW_COPY_AND_ASSIGN(Part);\n", """#ifdef TEST
  float host_voice_input_[kMaxPolyphony][kMaxBlockSize];
  float host_voice_filtered_[kMaxPolyphony][kMaxBlockSize];
  float host_voice_out_[kMaxPolyphony][kMaxBlockSize];
  float host_voice_aux_[kMaxPolyphony][kMaxBlockSize];

#endif
  DISALLOW_COPY_AND_ASSIGN(Part);
""", "host diagnostic storage")



# Route single-voice FMVoice and Plucker triggers through the sample cursors.
header = once(header, """  void RenderFMVoice(
      int32_t voice,
      const PerformanceState& performance_state,
      const Patch& patch,
      float frequency,
      float filter_cutoff,
      size_t size);""", """  void RenderFMVoice(
      int32_t voice,
      const PerformanceState& performance_state,
      const Patch& patch,
      float frequency,
      float filter_cutoff,
      size_t size,
      const StrumEvent* trigger_events,
      size_t trigger_event_count);""", "FMVoice declaration")

header = once(header, """  void RenderStringVoice(
      int32_t voice,
      const PerformanceState& performance_state,
      const Patch& patch,
      float frequency,
      float filter_cutoff,
      size_t size);""", """  void RenderStringVoice(
      int32_t voice,
      const PerformanceState& performance_state,
      const Patch& patch,
      float frequency,
      float filter_cutoff,
      size_t size,
      const StrumEvent* trigger_events,
      size_t trigger_event_count);""", "String declaration")

header = once(header, """      size_t modal_strum_offset, size_t modal_second_strum_offset);""", """      size_t modal_strum_offset, size_t modal_second_strum_offset,
      const StrumEvent* trigger_events, size_t trigger_event_count);""",
      "ProcessInternal declaration")

implementation = once(implementation, """    size_t size) {
  FMVoice& v = fm_voice_[voice];
  if (performance_state.internal_exciter &&
      voice == active_voice_ &&
      performance_state.strum) {
    v.TriggerInternalEnvelope();
  }

  v.set_frequency(frequency);
  v.set_ratio(patch.structure);
  v.set_brightness(patch.brightness);
  v.set_feedback_amount(patch.position);
  v.set_position(/*patch.position*/ 0.0f);
  v.set_damping(patch.damping);
  v.Process(resonator_input_, out_buffer_, aux_buffer_, size);
}""", """    size_t size,
    const StrumEvent* trigger_events,
    size_t trigger_event_count) {
  FMVoice& v = fm_voice_[voice];
  if (performance_state.internal_exciter &&
      voice == active_voice_ && performance_state.strum &&
      trigger_event_count == 0) {
    v.TriggerInternalEnvelope();
  }

  v.set_frequency(frequency);
  v.set_ratio(patch.structure);
  v.set_brightness(patch.brightness);
  v.set_feedback_amount(patch.position);
  v.set_position(/*patch.position*/ 0.0f);
  v.set_damping(patch.damping);
  if (performance_state.internal_exciter &&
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
  }
}""", "FMVoice event renderer")

implementation = once(implementation, """    size_t size) {
  // Compute number of strings and frequency.""", """    size_t size,
    const StrumEvent* trigger_events,
    size_t trigger_event_count) {
  // Compute number of strings and frequency.""", "String event renderer signature")

implementation = once(implementation, """  if (performance_state.internal_exciter) {
    if (voice == active_voice_ && performance_state.strum) {
      plucker_[voice].Trigger(frequency, filter_cutoff * 8.0f, patch.position);
    }
    plucker_[voice].Process(noise_burst_buffer_, size);
    for (size_t i = 0; i < size; ++i) {
      resonator_input_[i] += noise_burst_buffer_[i];
    }
  }""", """  if (performance_state.internal_exciter) {
    if (voice == active_voice_ && performance_state.strum &&
        trigger_event_count == 0) {
      plucker_[voice].Trigger(frequency, filter_cutoff * 8.0f, patch.position);
    }
    if (voice == active_voice_ && trigger_event_count) {
      PluckerTriggerEvent events[2];
      for (size_t i = 0; i < trigger_event_count; ++i) {
        events[i].sample_offset = trigger_events[i].sample_offset;
        events[i].frequency = frequency;
        events[i].cutoff = filter_cutoff * 8.0f;
        events[i].position = patch.position;
      }
      plucker_[voice].ProcessWithTriggerEvents(
          noise_burst_buffer_, size, events, trigger_event_count);
    } else {
      plucker_[voice].Process(noise_burst_buffer_, size);
    }
    for (size_t i = 0; i < size; ++i) {
      resonator_input_[i] += noise_burst_buffer_[i];
    }
  }""", "Plucker event renderer")

implementation = once(implementation, """    size_t modal_strum_offset,
    size_t modal_second_strum_offset) {""", """    size_t modal_strum_offset,
    size_t modal_second_strum_offset,
    const StrumEvent* trigger_events,
    size_t trigger_event_count) {""", "ProcessInternal event arguments")

implementation = once(implementation, """  if (event_count == 2 &&
      (model_ != RESONATOR_MODEL_MODAL || polyphony_ != 1)) return false;
  if (events[0].sample_offset != 0 &&
      (model_ != RESONATOR_MODEL_MODAL ||
       (polyphony_ < 1 || polyphony_ > 4))) return false;""", """  const bool single_voice_cursor_model = polyphony_ == 1 &&
      (model_ == RESONATOR_MODEL_FM_VOICE ||
       model_ == RESONATOR_MODEL_STRING ||
       model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
       model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED);
  if (event_count == 2 &&
      !(model_ == RESONATOR_MODEL_MODAL && polyphony_ == 1) &&
      !single_voice_cursor_model) return false;
  if (events[0].sample_offset != 0 &&
      !(model_ == RESONATOR_MODEL_MODAL &&
        (polyphony_ >= 1 && polyphony_ <= 4)) &&
      !single_voice_cursor_model) return false;""", "single-voice cursor model validation")

implementation = once(implementation, """  ProcessInternal(event_state, patch, in, out, aux, size,
                  events[0].sample_offset, second_offset);""", """  ProcessInternal(event_state, patch, in, out, aux, size,
                  events[0].sample_offset, second_offset,
                  events, event_count);""", "event API ProcessInternal call")

implementation = once(implementation, """void Part::Process(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size) {
  ProcessInternal(performance_state, patch, in, out, aux, size, 0, size);
}""", """void Part::Process(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size) {
  ProcessInternal(performance_state, patch, in, out, aux, size, 0, size,
                  NULL, 0);
}""", "legacy Process wrapper")

implementation = once(implementation, """      RenderFMVoice(
          voice, performance_state, patch, frequency, filter_cutoff, size);""", """      RenderFMVoice(
          voice, performance_state, patch, frequency, filter_cutoff, size,
          voice == active_voice_ ? trigger_events : NULL,
          voice == active_voice_ ? trigger_event_count : 0);""",
          "Part FMVoice event dispatch")

implementation = once(implementation, """      RenderStringVoice(
          voice, performance_state, patch, frequency, filter_cutoff, size);""", """      RenderStringVoice(
          voice, performance_state, patch, frequency, filter_cutoff, size,
          voice == active_voice_ ? trigger_events : NULL,
          voice == active_voice_ ? trigger_event_count : 0);""",
          "Part Plucker event dispatch")


header = once(header, "  float sympathetic_resonator_input_[kMaxBlockSize];", "  float sympathetic_resonator_input_[kMaxPolyphony][kMaxBlockSize];", "lane-local sympathetic feedback storage")
header = once(header, """#ifdef TEST
  float host_voice_input_[kMaxPolyphony][kMaxBlockSize];""", """#ifdef TEST
  float host_voice_input_[kMaxPolyphony][kMaxBlockSize];""", "lane feedback host accessor")
implementation = once(implementation, "input = sympathetic_resonator_input_;", "input = sympathetic_resonator_input_[voice];", "lane-local sympathetic input")
implementation = once(implementation, "sympathetic_resonator_input_[i] = gain * sum;", "sympathetic_resonator_input_[voice][i] = gain * sum;", "lane-local sympathetic feedback write")

PART_H.write_text(header)
PART_CC.write_text(implementation)
RESONATOR_H.write_text(resonator_header)
RESONATOR_CC.write_text(resonator_implementation)
print("Applied Modal sample-offset hook and continuous resonator frequency-event primitive.")
