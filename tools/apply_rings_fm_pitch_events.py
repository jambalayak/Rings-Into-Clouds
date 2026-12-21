#!/usr/bin/env python3
"""Add a sample-positioned FMVoice pitch cursor to the pinned Rings DSP."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
HEADER = DSP / "fm_voice.h"
SOURCE = DSP / "fm_voice.cc"

def once(text, old, new, label):
    if text.count(old) != 1:
        raise SystemExit("unexpected " + label + " anchor count")
    return text.replace(old, new, 1)

header = HEADER.read_text()
header = once(header, """  void Init();
  void Process(""", """#ifdef TEST
  bool DebugStateEquals(const FMVoice& other) const {
    return carrier_frequency_ == other.carrier_frequency_ &&
        ratio_ == other.ratio_ && brightness_ == other.brightness_ &&
        damping_ == other.damping_ && position_ == other.position_ &&
        feedback_amount_ == other.feedback_amount_ &&
        previous_carrier_frequency_ == other.previous_carrier_frequency_ &&
        previous_modulator_frequency_ == other.previous_modulator_frequency_ &&
        previous_brightness_ == other.previous_brightness_ &&
        previous_damping_ == other.previous_damping_ &&
        previous_feedback_amount_ == other.previous_feedback_amount_ &&
        amplitude_envelope_ == other.amplitude_envelope_ &&
        brightness_envelope_ == other.brightness_envelope_ &&
        gain_ == other.gain_ && fm_amount_ == other.fm_amount_ &&
        carrier_phase_ == other.carrier_phase_ &&
        modulator_phase_ == other.modulator_phase_ &&
        previous_sample_ == other.previous_sample_ &&
        follower_.DebugStateEquals(other.follower_);
  }
#endif
  void Init();
  void Process(""", "FMVoice debug state accessor")
source = SOURCE.read_text()
FOLLOWER_HEADER = DSP / "follower.h"
follower_header = FOLLOWER_HEADER.read_text()
follower_header = once(follower_header, """ private:
  NaiveSvf low_mid_filter_;""", """#ifdef TEST
  bool DebugStateEquals(const Follower& other) const {
    if (low_mid_filter_.lp() != other.low_mid_filter_.lp() ||
        low_mid_filter_.bp() != other.low_mid_filter_.bp() ||
        mid_high_filter_.lp() != other.mid_high_filter_.lp() ||
        mid_high_filter_.bp() != other.mid_high_filter_.bp() ||
        centroid_ != other.centroid_) return false;
    for (size_t i = 0; i < 3; ++i) {
      if (attack_[i] != other.attack_[i] ||
          decay_[i] != other.decay_[i] ||
          detector_[i] != other.detector_[i]) return false;
    }
    return true;
  }
#endif

 private:
  NaiveSvf low_mid_filter_;""", "follower debug state accessor")
FOLLOWER_HEADER.write_text(follower_header)
if "ProcessWithPitchEvents(" in header:
    raise SystemExit("FMVoice pitch-event overlay already applied")
header = once(header, "struct FMVoiceTriggerEvent { uint16_t sample_offset; };",
"""struct FMVoiceTriggerEvent { uint16_t sample_offset; };
struct FMVoicePitchEvent {
  uint16_t sample_offset;
  float normalized_frequency;
};""", "pitch event type")
header = once(header, """  bool ProcessWithTriggerEvents(const float* in, float* out, float* aux,
      size_t size, const FMVoiceTriggerEvent* events, size_t event_count);
""", """  bool ProcessWithTriggerEvents(const float* in, float* out, float* aux,
      size_t size, const FMVoiceTriggerEvent* events, size_t event_count);
  bool ProcessWithPitchEvents(const float* in, float* out, float* aux,
      size_t size, const FMVoicePitchEvent* events, size_t event_count);
""", "pitch event API")
begin = source.find("void FMVoice::Process(")
if begin < 0: raise SystemExit("missing FMVoice::Process")
brace = source.find("{", begin)
depth = 0
end = -1
for i in range(brace, len(source)):
    if source[i] == "{": depth += 1
    elif source[i] == "}":
        depth -= 1
        if depth == 0:
            end = i + 1
            break
if end < 0: raise SystemExit("unterminated FMVoice::Process")
method = source[begin:end]
method = method.replace(
    "void FMVoice::Process(const float* in, float* out, float* aux, size_t size)",
    "bool FMVoice::ProcessWithPitchEvents(const float* in, float* out, float* aux, size_t size, const FMVoicePitchEvent* events, size_t event_count)", 1)
method = once(method, "size_t event_count) {", """size_t event_count) {
  if (size == 0 || (event_count && !events)) return false;
  uint16_t previous_offset = 0;
  for (size_t i = 0; i < event_count; ++i) {
    const float frequency = events[i].normalized_frequency;
    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset) ||
        !std::isfinite(frequency) || !(frequency > 0.0f && frequency <= 0.5f)) {
      return false;
    }
    previous_offset = events[i].sample_offset;
  }
  if (!event_count) {
    Process(in, out, aux, size);
    return true;
  }
  size_t event_index = 0;
""", "method entry")
method = once(method, """  ParameterInterpolator carrier_increment(
      &previous_carrier_frequency_, carrier_frequency_, size);
  ParameterInterpolator modulator_increment(
      &previous_modulator_frequency_, modulator_frequency, size);
""", """  float carrier_value = previous_carrier_frequency_;
  float modulator_value = previous_modulator_frequency_;
  float carrier_step = (carrier_frequency_ - carrier_value) /
      static_cast<float>(size);
  float modulator_step = (modulator_frequency - modulator_value) /
      static_cast<float>(size);
""", "frequency interpolators")
method = once(method, "  while (size--) {", """  for (size_t sample = 0; sample < size; ++sample) {
    if (event_index < event_count &&
        events[event_index].sample_offset == sample) {
      const float target_carrier = events[event_index].normalized_frequency;
      float target_modulator = target_carrier * SemitonesToRatio(ratio);
      if (target_modulator > 0.5f) target_modulator = 0.5f;
      const float remaining = static_cast<float>(size - sample);
      carrier_step = (target_carrier - carrier_value) / remaining;
      modulator_step = (target_modulator - modulator_value) / remaining;
      carrier_frequency_ = target_carrier;
      modulator_frequency = target_modulator;
      ++event_index;
    }
""", "sample loop")
method = method.replace("modulator_increment.Next()", "(modulator_value += modulator_step)", 1)
method = method.replace("carrier_increment.Next()", "(carrier_value += carrier_step)", 1)
method = once(method, """  carrier_phase_ = carrier_phase;
  modulator_phase_ = modulator_phase;
  previous_sample_ = previous_sample;
}""", """  carrier_phase_ = carrier_phase;
  modulator_phase_ = modulator_phase;
  previous_sample_ = previous_sample;
  previous_carrier_frequency_ = carrier_value;
  previous_modulator_frequency_ = modulator_value;
  return true;
}""", "method exit")
source = source[:end] + "\n\n" + method + source[end:]
HEADER.write_text(header)
SOURCE.write_text(source)
