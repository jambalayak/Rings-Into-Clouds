#!/usr/bin/env python3
"""Apply the staged Rings strum-event API to the pinned host-test checkout."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PART_H = ROOT / "third_party/eurorack/rings/dsp/part.h"
PART_CC = ROOT / "third_party/eurorack/rings/dsp/part.cc"
RESONATOR_H = ROOT / "third_party/eurorack/rings/dsp/resonator.h"
RESONATOR_CC = ROOT / "third_party/eurorack/rings/dsp/resonator.cc"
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
  // Change resonant frequency at one sample without restarting the block's
  // position interpolation or resonator filter state.
  bool ProcessWithFrequencyEvent(
      const float* in, float* out, float* aux, size_t size,
      size_t event_offset, float event_frequency);
  """, "resonator event declaration")

resonator_event = """bool Resonator::ProcessWithFrequencyEvent(
    const float* in, float* out, float* aux, size_t size,
    size_t event_offset, float event_frequency) {
  // Reject invalid requests before advancing filter or interpolation state.
  if (size == 0 || event_offset >= size ||
      !(event_frequency > 0.0f && event_frequency < 0.49f)) {
    return false;
  }

  int32_t num_modes = ComputeFilters();
  ParameterInterpolator position(&previous_position_, position_, size);
  for (size_t sample = 0; sample < size; ++sample) {
    if (sample == event_offset) {
      frequency_ = event_frequency;
      // Recompute modal coefficients at the event boundary. Filter delay
      // elements and the full-block position interpolator remain continuous.
      num_modes = ComputeFilters();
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

"""
resonator_implementation = once(
  resonator_implementation, "\n}  // namespace rings",
  "\n" + resonator_event + "}  // namespace rings",
  "resonator event implementation")

header = once(header, "namespace rings {\n", """namespace rings {

// One source or a coincident T1|T2 pair at a sample position.
struct StrumEvent {
  uint16_t sample_offset;
  uint8_t source_mask;  // bit 0 = T1, bit 1 = T2
};

""", "namespace")
header = once(header, "  inline bool bypass() const { return bypass_; }\n", """  // Additive host API. One non-zero Modal event supports polyphony 1/2/4; two events support polyphony 1 only.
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
  int HostAllocatorVoice() const;
  int HostAfterRotationVoice() const;
  int HostBeforeOutputClearVoice() const;
  int HostAfterOutputClearVoice() const;
  int HostLoopEntryActiveVoice() const;
  int HostAfterAuxClearVoice() const;
  int HostAfterRenderVoice(int32_t voice) const;
  int HostAfterFilterVoice(int32_t voice) const;
  int HostAfterResonatorVoice(int32_t voice) const;
  int HostLoopEntryVoice(int32_t voice) const;
  int HostBeforeRenderDispatchVoice(int32_t voice) const;
  bool HostConfigurationDirty() const;
  int HostEntryActiveVoice() const;
  int HostConfiguredActiveVoice() const;
  int HostBeforeConfigureVoice() const;
  int HostAfterConfigureVoice() const;
  bool HostEntryConfigurationDirty() const;
  bool HostConfiguredConfigurationDirty() const;
  void HostVoiceEventTrace(int32_t voice, size_t* process_offset,
                           size_t* render_offset, int* delayed,
                           int* event_voice, int* active_voice,
                           int* strum, int* render_active,
                           int* render_strum) const;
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
  host_render_active_voice[voice] = active_voice_;
  host_render_strum[voice] = performance_state.strum ? 1 : 0;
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
  host_allocator_after_filter_voice[voice] = active_voice_;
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
  host_allocator_after_resonator_voice[voice] = active_voice_;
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
implementation = once(implementation, """  // Copy inputs to outputs when bypass mode is enabled.""", """#ifdef TEST
  host_allocator_entry_voice = active_voice_;
  host_allocator_entry_dirty = dirty_;
#endif
  // Copy inputs to outputs when bypass mode is enabled.""", "allocator entry capture");

implementation = once(implementation, """  ConfigureResonators();""", """#ifdef TEST
  host_allocator_before_configure_voice = active_voice_;
#endif
  ConfigureResonators();
#ifdef TEST
  host_allocator_after_configure_voice = active_voice_;
  host_allocator_configured_voice = active_voice_;
  host_allocator_configured_dirty = dirty_;
#endif""", "allocator before/after ConfigureResonators capture");

implementation = once(implementation, """    if (voice == active_voice_) {
      copy(&in[0], &in[size], &resonator_input_[0]);
    } else {
      fill(&resonator_input_[0], &resonator_input_[size], 0.0f);
    }""", """if (modal_delayed_event && polyphony_ > 1 &&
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
      host_before_render_dispatch_voice[voice] = active_voice_;
#endif
      PerformanceState voice_performance_state = performance_state;
      if (modal_delayed_event) {
        // Scope the excitation edge to the newly allocated voice. Do not
        // consult active_voice_ again inside the per-voice renderer.
        voice_performance_state.strum =
            performance_state.strum && voice == modal_event_new_voice;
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
        RenderModalVoice(
            voice, voice_performance_state, patch, frequency, filter_cutoff,
            size, 0, modal_second_strum_offset,
            frequency, filter_cutoff);
      }
#ifdef TEST
      host_allocator_after_render_voice[voice] = active_voice_;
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
       (polyphony_ != 1 && polyphony_ != 2 && polyphony_ != 4))) return false;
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
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_process_offset[trace_voice] = modal_strum_offset;
    host_delayed_flag[trace_voice] = modal_delayed_event ? 1 : 0;
    host_event_voice_flag[trace_voice] = 0;
    host_active_voice[trace_voice] = active_voice_;
    host_strum_flag[trace_voice] = performance_state.strum ? 1 : 0;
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

  note_[active_voice_] = note_filter_.note();

  if (modal_delayed_event && performance_state.strum) {
    modal_event_new_voice = active_voice_;
    modal_event_voice[modal_previous_voice] = true;
    modal_event_voice[modal_event_new_voice] = true;
  }
#ifdef TEST
  for (int32_t trace_voice = 0; trace_voice < polyphony_; ++trace_voice) {
    host_event_voice_flag[trace_voice] = modal_event_voice[trace_voice] ? 1 : 0;
    host_active_voice[trace_voice] = active_voice_;
  }
  HostAllocatorCheckpoint(this).after_rotation = active_voice_;
#endif""", "capture and schedule Modal event voices")

implementation = once(implementation, """  fill(&out[0], &out[size], 0.0f);
  fill(&aux[0], &aux[size], 0.0f);""", """#ifdef TEST
  HostAllocatorCheckpoint(this).before_clear = active_voice_;
#endif
  fill(&out[0], &out[size], 0.0f);
#ifdef TEST
  HostAllocatorCheckpoint(this).after_output_clear = active_voice_;
#endif
  fill(&aux[0], &aux[size], 0.0f);
#ifdef TEST
  HostAllocatorCheckpoint(this).after_aux_clear = active_voice_;
  HostAllocatorCheckpoint(this).loop_entry = active_voice_;
#endif""", "exact ProcessInternal buffer-clear and loop-entry checkpoints");

implementation = once(implementation, """void Part::RenderModalVoice(""", """#ifdef TEST
struct HostAllocatorCheckpointData {
  const Part* owner;
  int after_rotation;
  int before_clear;
  int after_output_clear;
  int after_aux_clear;
  int loop_entry;
};
static HostAllocatorCheckpointData host_allocator_checkpoints[8] = {};
static HostAllocatorCheckpointData& HostAllocatorCheckpoint(const Part* owner) {
  for (size_t i = 0; i < 8; ++i) {
    if (host_allocator_checkpoints[i].owner == owner) return host_allocator_checkpoints[i];
  }
  for (size_t i = 0; i < 8; ++i) {
    if (host_allocator_checkpoints[i].owner == NULL) {
      host_allocator_checkpoints[i].owner = owner;
      return host_allocator_checkpoints[i];
    }
  }
  return host_allocator_checkpoints[0];
}
static int host_allocator_after_filter_voice[kMaxPolyphony] = {};
static int host_allocator_after_resonator_voice[kMaxPolyphony] = {};
static int host_loop_entry_voice[kMaxPolyphony] = {};
static int host_before_render_dispatch_voice[kMaxPolyphony] = {};
static size_t host_process_offset[kMaxPolyphony] = {};
static size_t host_render_offset[kMaxPolyphony] = {};
static int host_delayed_flag[kMaxPolyphony] = {};
static int host_event_voice_flag[kMaxPolyphony] = {};
static int host_active_voice[kMaxPolyphony] = {};
static int host_previous_active_voice[kMaxPolyphony] = {};
static int host_allocator_entry_voice = 0;
static int host_allocator_after_rotation_voice = 0;
static int host_before_output_clear_voice = 0;
static int host_after_output_clear_voice = 0;
static int host_after_aux_clear_voice = 0;
static int host_allocator_after_render_voice[kMaxPolyphony] = {};
static int host_allocator_configured_voice = 0;
static int host_loop_entry_active_voice = 0;
static int host_allocator_before_configure_voice = 0;
static int host_allocator_after_configure_voice = 0;
static bool host_allocator_entry_dirty = false;
static bool host_allocator_configured_dirty = false;
static int host_strum_flag[kMaxPolyphony] = {};
static int host_render_active_voice[kMaxPolyphony] = {};
static int host_render_strum[kMaxPolyphony] = {};
#endif

void Part::RenderModalVoice(""", "host diagnostic globals before all render methods")

implementation = once(implementation, "/* static */\nfloat Part::model_gains_[]", """#ifdef TEST
int Part::HostAllocatorVoice() const { return active_voice_; }
int Part::HostAfterRotationVoice() const { return HostAllocatorCheckpoint(this).after_rotation; }
int Part::HostBeforeOutputClearVoice() const { return HostAllocatorCheckpoint(this).before_clear; }
int Part::HostAfterOutputClearVoice() const { return HostAllocatorCheckpoint(this).after_output_clear; }
int Part::HostLoopEntryActiveVoice() const { return HostAllocatorCheckpoint(this).loop_entry; }
int Part::HostAfterAuxClearVoice() const { return HostAllocatorCheckpoint(this).after_aux_clear; }
int Part::HostAfterRenderVoice(int32_t voice) const { return host_allocator_after_render_voice[voice]; }
int Part::HostAfterFilterVoice(int32_t voice) const { return host_allocator_after_filter_voice[voice]; }
int Part::HostAfterResonatorVoice(int32_t voice) const { return host_allocator_after_resonator_voice[voice]; }
int Part::HostLoopEntryVoice(int32_t voice) const { return host_loop_entry_voice[voice]; }
int Part::HostBeforeRenderDispatchVoice(int32_t voice) const { return host_before_render_dispatch_voice[voice]; }
bool Part::HostConfigurationDirty() const { return dirty_; }
int Part::HostEntryActiveVoice() const { return host_allocator_entry_voice; }
int Part::HostConfiguredActiveVoice() const { return host_allocator_configured_voice; }
int Part::HostBeforeConfigureVoice() const { return host_allocator_before_configure_voice; }
int Part::HostAfterConfigureVoice() const { return host_allocator_after_configure_voice; }
bool Part::HostEntryConfigurationDirty() const { return host_allocator_entry_dirty; }
bool Part::HostConfiguredConfigurationDirty() const { return host_allocator_configured_dirty; }

int Part::HostPreviousActiveVoice(int32_t voice) const {
  return host_previous_active_voice[voice];
}

void Part::HostVoiceEventTrace(
    int32_t voice, size_t* process_offset, size_t* render_offset,
    int* delayed, int* event_voice, int* active_voice, int* strum,
    int* render_active, int* render_strum) const {
  *process_offset = host_process_offset[voice];
  *render_offset = host_render_offset[voice];
  *delayed = host_delayed_flag[voice];
  *event_voice = host_event_voice_flag[voice];
  *active_voice = host_active_voice[voice];
  *strum = host_strum_flag[voice];
  *render_active = host_render_active_voice[voice];
  *render_strum = host_render_strum[voice];
  // Render-time state is appended to the existing diagnostic result via
  // the last two output slots (kept separate from audio buffers).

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

PART_H.write_text(header)
PART_CC.write_text(implementation)
RESONATOR_H.write_text(resonator_header)
RESONATOR_CC.write_text(resonator_implementation)
print("Applied Modal sample-offset hook and continuous resonator frequency-event primitive.")
