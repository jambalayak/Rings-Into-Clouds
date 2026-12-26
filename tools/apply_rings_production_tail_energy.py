#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add rolling DSP-state energy and a per-lane tail-drained query."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
RINGS = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
STMLIB = Path(os.environ.get("STMLIB_DSP_ROOT", ROOT / "third_party/eurorack/stmlib/dsp"))
COMPACT = Path(os.environ.get("COMPACT_DELAY_LINE", ROOT / "firmware/cxx/compact_delay_line.h"))

def once(text, old, new, label):
    if text.count(old) != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(text.count(old)))
    return text.replace(old, new, 1)

def edit(path, transform):
    text = path.read_text()
    updated = transform(text)
    path.write_text(updated)

# Float DelayLine: maintain the exact sum of squared stored samples incrementally.
def delay_line(text):
    if "double Energy() const" in text:
        return text
    text = once(text, "  DelayLine() { }", "  DelayLine() : energy_(0.0) { }", "DelayLine constructor")
    text = once(text, """    write_ptr_ = 0;
  }
  
  inline void set_delay""", """    write_ptr_ = 0;
    energy_ = 0.0;
  }
  
  inline void set_delay""", "DelayLine reset")
    text = once(text, """  inline void Write(const T sample) {
    line_[write_ptr_] = sample;
    write_ptr_ = (write_ptr_ - 1 + max_delay) % max_delay;
  }""", """  inline void Write(const T sample) {
    const double old_sample = static_cast<double>(line_[write_ptr_]);
    const double new_sample = static_cast<double>(sample);
    energy_ += new_sample * new_sample - old_sample * old_sample;
    if (energy_ < 0.0) energy_ = 0.0;
    line_[write_ptr_] = sample;
    write_ptr_ = (write_ptr_ - 1 + max_delay) % max_delay;
  }""", "DelayLine write")
    text = once(text, """  inline const T Read() const {
    return line_[(write_ptr_ + delay_) % max_delay];
  }""", """  inline double Energy() const { return energy_; }

  inline const T Read() const {
    return line_[(write_ptr_ + delay_) % max_delay];
  }""", "DelayLine energy accessor")
    text = once(text, """ private:
  size_t write_ptr_;
  size_t delay_;
  T line_[max_delay];""", """ private:
  size_t write_ptr_;
  size_t delay_;
  double energy_;
  T line_[max_delay];""", "DelayLine energy storage")
    return text
edit(STMLIB / "delay_line.h", delay_line)

# Packed target String delay lines use an integer rolling sum so energy tracking
# adds no per-write floating-point drift.
def compact_delay_line(text):
    if "double Energy() const" in text:
        return text
    text = once(text, "CompactDelayLine() : write_ptr_(0), delay_(1), saturation_count_(0) { }",
                "CompactDelayLine() : write_ptr_(0), delay_(1), saturation_count_(0), energy_sum_squares_(0) { }",
                "CompactDelayLine constructor")
    text = once(text, """    saturation_count_ = 0;
  }

  inline void set_delay""", """    saturation_count_ = 0;
    energy_sum_squares_ = 0;
  }

  inline void set_delay""", "CompactDelayLine reset")
    text = once(text, """    line_[write_ptr_] = static_cast<int16_t>(q);
    write_ptr_ = (write_ptr_ - 1 + max_delay) % max_delay;""", """    const int16_t encoded = static_cast<int16_t>(q);
    // A signed 16-bit code squared is at most 2^30, and the
    // difference is within [-2^30, 2^30]. Widen only the exact delta.
    const int32_t old_value = line_[write_ptr_];
    const int32_t new_value = encoded;
    const int32_t delta = new_value * new_value - old_value * old_value;
    energy_sum_squares_ += static_cast<uint64_t>(delta);
    line_[write_ptr_] = encoded;
    write_ptr_ = (write_ptr_ - 1 + max_delay) % max_delay;""", "CompactDelayLine write")
    text = once(text, """  uint32_t saturation_count() const { return saturation_count_; }

 private:""", """  uint32_t saturation_count() const { return saturation_count_; }
  double Energy() const {
    const double divisor = static_cast<double>(scale) * scale;
    return static_cast<double>(energy_sum_squares_) / divisor;
  }

 private:""", "CompactDelayLine energy accessor")
    text = once(text, """  uint32_t saturation_count_;
  int16_t line_[max_delay];""", """  uint32_t saturation_count_;
  uint64_t energy_sum_squares_;
  int16_t line_[max_delay];""", "CompactDelayLine energy storage")
    return text
edit(COMPACT, compact_delay_line)

# Filter state accessors are production methods: only dynamic integrator state
# contributes, not frequency/Q control coefficients.
def filters(text):
    if "double StateEnergy() const" in text:
        return text
    text = once(text, """  inline float g() const { return g_; }
  inline float r() const { return r_; }""", """  inline double StateEnergy() const {
    const double a = state_1_;
    const double b = state_2_;
    return a * a + b * b;
  }

  inline float g() const { return g_; }
  inline float r() const { return r_; }""", "Svf state energy")
    text = once(text, """ private:
  float pole_;
  float x_;
  float y_;
};""", """ public:
  inline double StateEnergy() const {
    const double x = x_;
    const double y = y_;
    return x * x + y * y;
  }

 private:
  float pole_;
  float x_;
  float y_;
};""", "DCBlocker state energy")
    text = once(text, """  inline float lp() const { return lp_; }
  inline float bp() const { return bp_; }""", """  inline double StateEnergy() const {
    const double lp = lp_;
    const double bp = bp_;
    return lp * lp + bp * bp;
  }

  inline float lp() const { return lp_; }
  inline float bp() const { return bp_; }""", "NaiveSvf state energy")
    return text
edit(STMLIB / "filter.h", filters)

# String family model-local state.
def string_header(text):
    if "double TailEnergy() const" in text:
        return text
    text = once(text, """  inline float Process(float x) {
    float h0""", """  inline double HistoryEnergy() const {
    const double a = x_;
    const double b = x__;
    return a * a + b * b;
  }

  inline float Process(float x) {
    float h0""", "DampingFilter history energy")
    text = once(text, """  inline StringDelayLine* mutable_string() { return &string_; }""", """  inline double TailEnergy() const {
    double sum = string_.Energy() + stretch_.Energy();
    sum += fir_damping_filter_.HistoryEnergy();
    sum += iir_damping_filter_.StateEnergy();
    sum += dc_blocker_.StateEnergy();
    const double values[] = {
      out_sample_[0], out_sample_[1], aux_sample_[0], aux_sample_[1],
      curved_bridge_
    };
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
      sum += values[i] * values[i];
    return sum;
  }

  inline StringDelayLine* mutable_string() { return &string_; }""", "String tail energy")
    return text
edit(RINGS / "string.h", string_header)

def plucker_header(text):
    if "double TailEnergy() const" in text:
        return text
    text = once(text, """  void Process(float* out, size_t size) {""", """  double TailEnergy() const {
    return comb_filter_.Energy() + svf_.StateEnergy();
  }
  bool HasPendingExcitation() const { return remaining_samples_ != 0; }

  void Process(float* out, size_t size) {""", "Plucker tail energy")
    return text
edit(RINGS / "plucker.h", plucker_header)

def follower_header(text):
    if "double TailEnergy() const" not in text:
        text = once(text, """  void Process(
      float sample,""", """  double TailEnergy() const {
    double sum = low_mid_filter_.StateEnergy() +
                 mid_high_filter_.StateEnergy() +
                 static_cast<double>(centroid_) * centroid_;
    for (int32_t i = 0; i < 3; ++i) {
      const double value = detector_[i];
      sum += value * value;
    }
    return sum;
  }

  void Process(
      float sample,""", "Follower tail energy")
    return text
edit(RINGS / "follower.h", follower_header)

def fm_header(text):
    if "double TailEnergy() const" not in text:
        text = once(text, """  inline void TriggerInternalEnvelope() {""", """  double TailEnergy() const {
    const double values[] = {
      amplitude_envelope_, brightness_envelope_, gain_, fm_amount_,
      previous_sample_
    };
    double sum = follower_.TailEnergy();
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
      sum += values[i] * values[i];
    return sum;
  }

  inline void TriggerInternalEnvelope() {""", "FMVoice tail energy")
    return text
edit(RINGS / "fm_voice.h", fm_header)

def resonator_header(text):
    if "double TailEnergy() const" in text:
        return text
    text = once(text, """  inline void set_frequency(float frequency) {""", """  double TailEnergy() const {
    double sum = 0.0;
    for (int32_t i = 0; i < num_modes_; ++i)
      sum += f_[i].StateEnergy();
    return sum;
  }

  // Keep a separate local subtotal exactly as TailEnergy() does, then
  // add the unchanged excitation-filter energy in the same order.
  bool TailEnergyWithin(double base, double threshold) const {
    double sum = 0.0;
    for (int32_t i = 0; i < num_modes_; ++i) {
      sum += f_[i].StateEnergy();
      if (!(base + sum <= threshold)) return false;
    }
    return base + sum <= threshold;
  }

  inline void set_frequency(float frequency) {""", "Resonator tail energy")
    text = once(text, """  int32_t resolution_;
  
  stmlib::Svf f_[kMaxModes];""", """  int32_t resolution_;
  int32_t num_modes_;

  stmlib::Svf f_[kMaxModes];""", "Resonator active mode count")
    return text
edit(RINGS / "resonator.h", resonator_header)

def resonator_source(text):
    if "num_modes_ = num_modes;" in text:
        return text
    text = once(text, """  previous_position_ = 0.0f;
  set_resolution(kMaxModes);""", """  previous_position_ = 0.0f;
  num_modes_ = 0;
  set_resolution(kMaxModes);""", "Resonator mode count initialisation")
    text = once(text, """  return num_modes;
}

void Resonator::Process(""", """  num_modes_ = num_modes;
  return num_modes;
}

void Resonator::Process(""", "Resonator mode count update")
    return text
edit(RINGS / "resonator.cc", resonator_source)

def part_header(text):
    if "VoiceTailDrained(" in text:
        return text
    text = once(text, """  bool ProcessWithVoiceCommands(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      const ric::rings_event::LaneCommandSchedule& schedule);""", """  bool ProcessWithVoiceCommands(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      const ric::rings_event::LaneCommandSchedule& schedule);
  // Per-lane energy includes resonator/filter histories and stored delay-line
  // samples. A released lane is reusable only when this falls below threshold.
  double VoiceTailEnergy(int32_t voice) const;
  bool VoiceTailDrained(int32_t voice) const;
#ifdef TEST
  bool HostVoiceTailDrainedReference(int32_t voice) const;
  double HostVoiceTailStateSumSquares(int32_t voice) const {
    return VoiceTailEnergy(voice);
  }
  double HostFMVoiceStateSumSquares(int32_t voice) const {
    return voice >= 0 && voice < kMaxPolyphony
        ? fm_voice_[voice].TailEnergy() : 0.0;
  }
  bool HostVoicePendingExcitation(int32_t voice) const {
    return voice >= 0 && voice < polyphony_ &&
        (model_ == RESONATOR_MODEL_STRING ||
         model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
         model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) &&
        plucker_[voice].HasPendingExcitation();
  }
#endif""", "Part production tail API")
    return text
edit(RINGS / "part.h", part_header)

def part_source(text):
    if "bool Part::VoiceTailDrained(" in text:
        return text
    method = r"""
double Part::VoiceTailEnergy(int32_t voice) const {
  if (voice < 0 || voice >= polyphony_) return 1.0e30;
  double sum = excitation_filter_[voice].StateEnergy();
  if (model_ == RESONATOR_MODEL_MODAL) {
    return sum + resonator_[voice].TailEnergy();
  }
  if (model_ == RESONATOR_MODEL_FM_VOICE) {
    return sum + fm_voice_[voice].TailEnergy();
  }
  if (model_ != RESONATOR_MODEL_STRING &&
      model_ != RESONATOR_MODEL_SYMPATHETIC_STRING &&
      model_ != RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) {
    return 1.0e30;
  }
  sum += dc_blocker_[voice].StateEnergy();
  sum += plucker_[voice].TailEnergy();
  const int32_t num_strings =
      model_ == RESONATOR_MODEL_STRING ? 1 : 2 * kMaxPolyphony / polyphony_;
  for (int32_t string = 0; string < num_strings; ++string) {
    const int32_t index = voice + string * polyphony_;
    sum += string_[index].TailEnergy();
  }
  if (model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
      model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) {
    for (size_t sample = 0; sample < kMaxBlockSize; ++sample) {
      const double feedback = sympathetic_resonator_input_[voice][sample];
      sum += feedback * feedback;
    }
  }
  return sum;
}

bool Part::VoiceTailDrained(int32_t voice) const {
  if (voice < 0 || voice >= polyphony_ || owner_active_[voice]) return false;
  if ((model_ == RESONATOR_MODEL_STRING ||
       model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
       model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) &&
      plucker_[voice].HasPendingExcitation()) return false;
  // All contributions are squares or nonnegative rolling sums.
  // Once a partial sum exceeds the original threshold (or is NaN),
  // the full sum cannot pass. Keep the exact order and double precision
  // for any candidate that might actually be drained.
  const double threshold = 1.0e-10;
  double sum = excitation_filter_[voice].StateEnergy();
  if (!(sum <= threshold)) return false;
  if (model_ == RESONATOR_MODEL_MODAL)
    return resonator_[voice].TailEnergyWithin(sum, threshold);
  if (model_ == RESONATOR_MODEL_FM_VOICE)
    return sum + fm_voice_[voice].TailEnergy() <= threshold;
  if (model_ != RESONATOR_MODEL_STRING &&
      model_ != RESONATOR_MODEL_SYMPATHETIC_STRING &&
      model_ != RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) return false;
  sum += dc_blocker_[voice].StateEnergy();
  if (!(sum <= threshold)) return false;
  sum += plucker_[voice].TailEnergy();
  if (!(sum <= threshold)) return false;
  const int32_t num_strings =
      model_ == RESONATOR_MODEL_STRING ? 1 : 2 * kMaxPolyphony / polyphony_;
  for (int32_t string = 0; string < num_strings; ++string) {
    const int32_t index = voice + string * polyphony_;
    sum += string_[index].TailEnergy();
    if (!(sum <= threshold)) return false;
  }
  if (model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
      model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) {
    for (size_t sample = 0; sample < kMaxBlockSize; ++sample) {
      const double feedback = sympathetic_resonator_input_[voice][sample];
      sum += feedback * feedback;
      if (!(sum <= threshold)) return false;
    }
  }
  return sum <= threshold;
}

#ifdef TEST
bool Part::HostVoiceTailDrainedReference(int32_t voice) const {
  if (voice < 0 || voice >= polyphony_ || owner_active_[voice]) return false;
  if ((model_ == RESONATOR_MODEL_STRING ||
       model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
       model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) &&
      plucker_[voice].HasPendingExcitation()) return false;
  return VoiceTailEnergy(voice) <= 1.0e-10;
}
#endif

"""
    return once(text, "/* static */\nfloat Part::model_gains_[] = {",
                method + "/* static */\nfloat Part::model_gains_[] = {",
                "Part tail API implementation")
edit(RINGS / "part.cc", part_source)

print("Added incremental delay-line energy and production per-lane tail-drained queries.")
