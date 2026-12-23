#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add exact-sample frequency events to the uninterrupted Rings String loop."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get(
    "RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
HEADER = RINGS_DSP / "string.h"
SOURCE = RINGS_DSP / "string.cc"
header = HEADER.read_text()
source = SOURCE.read_text()

if "ProcessWithFrequencyEvents(" in header or "String::ProcessWithFrequencyEvents(" in source:
    if "ProcessWithFrequencyEvents(" in header and "String::ProcessWithFrequencyEvents(" in source:
        print("String frequency-event API already present")
        raise SystemExit(0)
    raise SystemExit("String frequency-event API declaration/definition mismatch")

def once(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return text.replace(old, new, 1)

header = once(header, """  void Init(bool enable_dispersion);
  void Process(const float* in, float* out, float* aux, size_t size);
  """, """  void Init(bool enable_dispersion);
  void Process(const float* in, float* out, float* aux, size_t size);
  struct FrequencyEvent {
    size_t sample_offset;
    float frequency;
  };
  // Frequency changes are applied at exact input-sample boundaries inside
  // one uninterrupted render loop. Existing delay/filter histories survive.
  bool ProcessWithFrequencyEvents(
      const float* in, float* out, float* aux, size_t size,
      const FrequencyEvent* events, size_t event_count);
  """, "String public API")
header = once(header, """  template<bool enable_dispersion>
  void ProcessInternal(const float* in, float* out, float* aux, size_t size);""", """  template<bool enable_dispersion>
  void ProcessInternal(const float* in, float* out, float* aux, size_t size,
                       const FrequencyEvent* events, size_t event_count);""",
  "String internal API")

source = once(source, """namespace rings {
  
using namespace std;""", """namespace rings {

namespace {
// ParameterInterpolator's state is intentionally private. This equivalent
// local form adds target retargeting without changing pinned stmlib or the
// legacy interpolation schedule: Next() advances only when the String ticks.
class RetargetableInterpolator {
 public:
  RetargetableInterpolator(float* state, float target, size_t size)
      : state_(state), value_(*state),
        increment_((target - *state) / static_cast<float>(size)) { }
  ~RetargetableInterpolator() { *state_ = value_; }
  inline float Next() {
    value_ += increment_;
    return value_;
  }
  inline void SetTarget(float target, size_t remaining_samples) {
    if (remaining_samples) {
      increment_ = (target - value_) /
          static_cast<float>(remaining_samples);
    } else {
      value_ = target;
      increment_ = 0.0f;
    }
  }
 private:
  float* state_;
  float value_;
  float increment_;
};
}  // namespace

using namespace std;""", "retargetable interpolation helper")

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
  size_t next_event = 0;
  float delay = 1.0f / frequency_;""", "String processing signature")

source = once(source, """  ParameterInterpolator delay_modulation(
      &delay_, delay, size);""", """  RetargetableInterpolator delay_modulation(
      &delay_, delay, size);""", "retargetable delay interpolation")
source = once(source, """  ParameterInterpolator damping_compensation_modulation(
      &previous_damping_compensation_,
      1.0f - Interpolate(lut_svf_shift, damping_cutoff, 1.0f),
      size);""", """  RetargetableInterpolator damping_compensation_modulation(
      &previous_damping_compensation_,
      1.0f - Interpolate(lut_svf_shift, damping_cutoff, 1.0f),
      size);""", "retargetable damping compensation")

source = once(source, """  while (size--) {
    src_phase_ += src_ratio;""", """  while (size--) {
    // Validate the entire event list in the public entry point. At this
    // boundary only scalar targets/coefficients are retargeted; the delay
    // lines, resampler phase, damping histories and bridge state are untouched.
    if (next_event < event_count &&
        sample_index == events[next_event].sample_offset) {
      frequency_ = events[next_event].frequency;
      delay = 1.0f / frequency_;
      CONSTRAIN(delay, 4.0f, kDelayLineSize - 4.0f);
      src_ratio = delay * frequency_;
      if (src_ratio >= 0.9999f) {
        src_phase_ = 1.0f;
        src_ratio = 1.0f;
      }
      const size_t remaining = block_size - sample_index;
      delay_modulation.SetTarget(delay, remaining);

      // Recalculate the frequency-dependent damping coefficients at this
      // exact sample. Configure() retargets the existing FIR state; the IIR
      // setter changes coefficients without reinitializing its state.
      float event_lf_damping = damping_ * (2.0f - damping_);
      float event_rt60 = 0.07f *
          SemitonesToRatio(event_lf_damping * 96.0f) * kSampleRate;
      float event_rt60_base_2_12 = max(
          -120.0f * delay / src_ratio / event_rt60, -127.0f);
      float event_damping_coefficient =
          SemitonesToRatio(event_rt60_base_2_12);
      float event_damping_cutoff = min(
          24.0f + damping_ * damping_ * 48.0f +
              brightness_ * brightness_ * 24.0f,
          84.0f);
      float event_damping_f = min(
          frequency_ * SemitonesToRatio(event_damping_cutoff), 0.499f);
      float event_brightness = brightness_ * brightness_;
      if (damping_ >= 0.95f) {
        float to_infinite = 20.0f * (damping_ - 0.95f);
        event_damping_coefficient += to_infinite *
            (1.0f - event_damping_coefficient);
        event_brightness += to_infinite * (1.0f - event_brightness);
        event_damping_f += to_infinite * (0.4999f - event_damping_f);
        event_damping_cutoff += to_infinite *
            (128.0f - event_damping_cutoff);
      }
      fir_damping_filter_.Configure(
          event_damping_coefficient, event_brightness, remaining);
      iir_damping_filter_.set_f_q<FREQUENCY_ACCURATE>(
          event_damping_f, 0.5f);
      damping_compensation_modulation.SetTarget(
          1.0f - Interpolate(lut_svf_shift, event_damping_cutoff, 1.0f),
          remaining);
      ++next_event;
    }

    src_phase_ += src_ratio;""", "sample-loop event application")

source = once(source, """    in++;
  }
}

void String::Process(const float* in, float* out, float* aux, size_t size) {
  if (enable_dispersion_) {
    ProcessInternal<true>(in, out, aux, size);
  } else {
    ProcessInternal<false>(in, out, aux, size);
  }
}""", """    in++;
    ++sample_index;
  }
}

void String::Process(const float* in, float* out, float* aux, size_t size) {
  if (enable_dispersion_) {
    ProcessInternal<true>(in, out, aux, size, NULL, 0);
  } else {
    ProcessInternal<false>(in, out, aux, size, NULL, 0);
  }
}

bool String::ProcessWithFrequencyEvents(
    const float* in, float* out, float* aux, size_t size,
    const FrequencyEvent* events, size_t event_count) {
  // Reject malformed timelines before changing frequency, output, or DSP
  // history. Strictly increasing offsets make every event unambiguous.
  if (!size || (event_count && !events) || event_count > size) return false;
  size_t previous_offset = 0;
  for (size_t i = 0; i < event_count; ++i) {
    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset) ||
        !(events[i].frequency > 0.0f && events[i].frequency < 0.49f)) {
      return false;
    }
    previous_offset = events[i].sample_offset;
  }
  if (!event_count) {
    Process(in, out, aux, size);
    return true;
  }
  if (enable_dispersion_) {
    ProcessInternal<true>(in, out, aux, size, events, event_count);
  } else {
    ProcessInternal<false>(in, out, aux, size, events, event_count);
  }
  return true;
}""", "String public event dispatch")

HEADER.write_text(header)
SOURCE.write_text(source)
print("Added validated exact-sample String frequency events in one uninterrupted sample loop.")
