#!/usr/bin/env python3
"""Add a product-owned sample-positioned frequency cursor to pinned Rings String."""
from pathlib import Path
import os

rings = Path(os.environ.get("RINGS_DSP_ROOT", "third_party/eurorack/rings/dsp"))
stmlib = Path(os.environ.get("STMLIB_DSP_ROOT", "third_party/eurorack/stmlib/dsp"))
header_path = rings / "string.h"
source_path = rings / "string.cc"
interp_path = stmlib / "parameter_interpolator.h"
header = header_path.read_text()
source = source_path.read_text()
interp = interp_path.read_text()

def once(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit(f"unexpected {label} anchor count: {count}")
    return text.replace(old, new, 1)

if "ProcessWithFrequencyEvents(" in header or "Retarget(float new_value" in interp:
    raise SystemExit("String frequency cursor overlay already applied")

interp = once(interp, """  inline float Next() {
    value_ += increment_;
    return value_;
  }
  """, """  inline float Next() {
    value_ += increment_;
    return value_;
  }

  // Retarget an active block ramp from its current cursor value. The caller
  // supplies the number of output samples remaining, including this sample.
  inline void Retarget(float new_value, size_t remaining) {
    increment_ = remaining
        ? (new_value - value_) / static_cast<float>(remaining)
        : 0.0f;
  }
  """, "ParameterInterpolator cursor")
header = once(header, """  void Process(const float* in, float* out, float* aux, size_t size);
  """, """  void Process(const float* in, float* out, float* aux, size_t size);

  struct FrequencyEvent {
    size_t sample_offset;
    float frequency;
    float glide;
  };
  bool ProcessWithFrequencyEvents(
      const float* in, float* out, float* aux, size_t size,
      const FrequencyEvent* events, size_t event_count);
  """, "String public API")
header = once(header, """  template<bool enable_dispersion>
  void ProcessInternal(const float* in, float* out, float* aux, size_t size);
  """, """  template<bool enable_dispersion>
  void ProcessInternal(const float* in, float* out, float* aux, size_t size,
                       const FrequencyEvent* events, size_t event_count);
  """, "String internal API")
source = once(source, """    const float* in,
    float* out,
    float* aux,
    size_t size) {
  float delay = 1.0f / frequency_;""", """    const float* in,
    float* out,
    float* aux,
    size_t size,
    const FrequencyEvent* events,
    size_t event_count) {
  const size_t block_size = size;
  size_t sample_index = 0;
  float delay = 1.0f / frequency_;""", "ProcessInternal signature")
source = once(source, """  while (size--) {
    src_phase_ += src_ratio;""", """  while (size--) {
    if (events && event_count) {
      while (next_event_ < event_count &&
             events[next_event_].sample_offset == sample_index) {
        const FrequencyEvent& event = events[next_event_];
        // Preserve upstream's per-string glide rule before deriving targets.
        frequency_ += event.glide * (event.frequency - frequency_);
        float event_delay = 1.0f / frequency_;
        CONSTRAIN(event_delay, 4.0f, kDelayLineSize - 4.0f);
        float event_src_ratio = event_delay * frequency_;
        if (event_src_ratio >= 0.9999f) {
          src_phase_ = 1.0f;
          event_src_ratio = 1.0f;
        }
        src_ratio = event_src_ratio;

        float lf_damping_event = damping_ * (2.0f - damping_);
        float rt60_event = 0.07f *
            SemitonesToRatio(lf_damping_event * 96.0f) * kSampleRate;
        float rt60_base_event = max(
            -120.0f * event_delay / src_ratio / rt60_event, -127.0f);
        float damping_coefficient_event =
            SemitonesToRatio(rt60_base_event);
        float brightness_event = brightness_ * brightness_;
        float damping_cutoff_event = min(
            24.0f + damping_ * damping_ * 48.0f +
                brightness_ * brightness_ * 24.0f,
            84.0f);
        float damping_f_event = min(
            frequency_ * SemitonesToRatio(damping_cutoff_event), 0.499f);
        if (damping_ >= 0.95f) {
          float to_infinite = 20.0f * (damping_ - 0.95f);
          damping_coefficient_event +=
              to_infinite * (1.0f - damping_coefficient_event);
          brightness_event += to_infinite * (1.0f - brightness_event);
          damping_f_event += to_infinite * (0.4999f - damping_f_event);
          damping_cutoff_event +=
              to_infinite * (128.0f - damping_cutoff_event);
        }
        // These cursors advance only when the string delay line consumes
        // a source sample. At sub-11.7 Hz, count actual future crossings,
        // not output frames, so retargeting preserves the upstream ramp rate.
        size_t remaining_updates = 0;
        float phase_cursor = src_phase_;
        for (size_t frame = sample_index; frame < block_size; ++frame) {
          phase_cursor += src_ratio;
          if (phase_cursor > 1.0f) {
            phase_cursor -= 1.0f;
            ++remaining_updates;
          }
        }
        delay_modulation.Retarget(event_delay, remaining_updates);
        fir_damping_filter_.Configure(
            damping_coefficient_event, brightness_event, remaining_updates);
        iir_damping_filter_.set_f_q<FREQUENCY_ACCURATE>(
            damping_f_event, 0.5f);
        damping_compensation_modulation.Retarget(
            1.0f - Interpolate(lut_svf_shift, damping_cutoff_event, 1.0f),
            remaining_updates);
        ++next_event_;
      }
    }
    src_phase_ += src_ratio;""", "sample loop cursor")
# Keep the source loop's output ordering and state updates unchanged.
source = once(source, """    in++;
  }
}""", """    in++;
    ++sample_index;
  }
}""", "sample cursor increment")
source = once(source, """  ParameterInterpolator damping_compensation_modulation(
      &previous_damping_compensation_,
      1.0f - Interpolate(lut_svf_shift, damping_cutoff, 1.0f),
      size);

  while (size--) {""", """  ParameterInterpolator damping_compensation_modulation(
      &previous_damping_compensation_,
      1.0f - Interpolate(lut_svf_shift, damping_cutoff, 1.0f),
      size);
  size_t next_event_ = 0;

  while (size--) {""", "event cursor declaration")
source = once(source, """  while (size--) {
    src_phase_ += src_ratio;""", """  while (size--) {
    if (events && event_count) {# Replace public Process wrapper and append validated API.
source = once(source, """void String::Process(const float* in, float* out, float* aux, size_t size) {
  if (enable_dispersion_) {
    ProcessInternal<true>(in, out, aux, size);
  } else {
    ProcessInternal<false>(in, out, aux, size);
  }
}""", """void String::Process(const float* in, float* out, float* aux, size_t size) {
  if (enable_dispersion_) {
    ProcessInternal<true>(in, out, aux, size, NULL, 0);
  } else {
    ProcessInternal<false>(in, out, aux, size, NULL, 0);
  }
}

bool String::ProcessWithFrequencyEvents(
    const float* in, float* out, float* aux, size_t size,
    const FrequencyEvent* events, size_t event_count) {
  // Validate the complete timeline before mutating String or output state.
  if (!size || !events || !event_count || event_count > size) return false;
  size_t previous = 0;
  for (size_t i = 0; i < event_count; ++i) {
    const FrequencyEvent& event = events[i];
    if (event.sample_offset >= size ||
        (i && event.sample_offset <= previous) ||
        !(event.frequency > 0.0f && event.frequency < 0.49f) ||
        !(event.glide >= 0.0f && event.glide <= 1.0f) ||
        !std::isfinite(event.frequency) || !std::isfinite(event.glide)) {
      return false;
    }
    previous = event.sample_offset;
  }
  if (enable_dispersion_) {
    ProcessInternal<true>(in, out, aux, size, events, event_count);
  } else {
    ProcessInternal<false>(in, out, aux, size, events, event_count);
  }
  return true;
}""", "public Process wrapper")
header_path.write_text(header)
source_path.write_text(source)
interp_path.write_text(interp)
print("Applied validated, continuous String frequency-event cursor overlay.")
