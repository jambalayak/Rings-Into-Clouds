#!/usr/bin/env python3
"""Add continuous FMVoice pitch ramps alongside sample-positioned triggers."""
from pathlib import Path
import os

root = Path(__file__).resolve().parents[1]
rings = Path(os.environ.get("RINGS_DSP_ROOT", root / "third_party/eurorack/rings/dsp"))
header_path = rings / "fm_voice.h"
source_path = rings / "fm_voice.cc"
header = header_path.read_text()
source = source_path.read_text()

def once(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return text.replace(old, new, 1)

if "ProcessWithFrequencyAndTriggerEvents(" in header:
    raise SystemExit("FMVoice frequency cursor overlay already applied")

header = once(header, """struct FMVoiceTriggerEvent { uint16_t sample_offset; };
class FMVoice {""", """struct FMVoiceTriggerEvent { uint16_t sample_offset; };
struct FMVoiceFrequencyEvent {
  uint16_t sample_offset;
  float frequency;
  float glide;
};
class FMVoice {""", "FMVoice frequency event type")

header = once(header, """  bool ProcessWithTriggerEvents(const float* in, float* out, float* aux,
      size_t size, const FMVoiceTriggerEvent* events, size_t event_count);
""", """  bool ProcessWithTriggerEvents(const float* in, float* out, float* aux,
      size_t size, const FMVoiceTriggerEvent* events, size_t event_count);
  bool ProcessWithFrequencyAndTriggerEvents(
      const float* in, float* out, float* aux, size_t size,
      const FMVoiceTriggerEvent* trigger_events, size_t trigger_event_count,
      const FMVoiceFrequencyEvent* frequency_events,
      size_t frequency_event_count);
""", "FMVoice combined event API")

source = once(source, """bool FMVoice::ProcessWithTriggerEvents(const float* in, float* out, float* aux, size_t size, const FMVoiceTriggerEvent* events, size_t event_count) {""", """bool FMVoice::ProcessWithFrequencyAndTriggerEvents(
    const float* in, float* out, float* aux, size_t size,
    const FMVoiceTriggerEvent* events, size_t event_count,
    const FMVoiceFrequencyEvent* frequency_events,
    size_t frequency_event_count) {""", "FMVoice combined method signature")

source = once(source, """  if (event_count && !events) return false;
  uint16_t previous_offset = 0;
  for (size_t i = 0; i < event_count; ++i) {
    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset)) return false;
    previous_offset = events[i].sample_offset;
  }
  size_t event_index = 0;
""", """  if ((event_count && !events) ||
      (frequency_event_count && !frequency_events) ||
      event_count > size || frequency_event_count > size) return false;
  uint16_t previous_offset = 0;
  for (size_t i = 0; i < event_count; ++i) {
    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset)) return false;
    previous_offset = events[i].sample_offset;
  }
  uint16_t previous_frequency_offset = 0;
  for (size_t i = 0; i < frequency_event_count; ++i) {
    if (frequency_events[i].sample_offset >= size ||
        (i && frequency_events[i].sample_offset <= previous_frequency_offset) ||
        !(frequency_events[i].frequency > 0.0f &&
          frequency_events[i].frequency < 0.49f) ||
        !(frequency_events[i].glide >= 0.0f &&
          frequency_events[i].glide <= 1.0f)) return false;
    previous_frequency_offset = frequency_events[i].sample_offset;
  }
  size_t event_index = 0;
  size_t frequency_event_index = 0;
""", "FMVoice event validation")

source = once(source, """  for (size_t sample = 0; sample < size; ++sample) {
    if (event_index < event_count &&
        events[event_index].sample_offset == sample) {
      TriggerInternalEnvelope();
      ++event_index;
    }""", """  for (size_t sample = 0; sample < size; ++sample) {
    while (frequency_event_index < frequency_event_count &&
           frequency_events[frequency_event_index].sample_offset == sample) {
      const FMVoiceFrequencyEvent& event =
          frequency_events[frequency_event_index];
      carrier_frequency_ += event.glide *
          (event.frequency - carrier_frequency_);
      modulator_frequency = carrier_frequency_ * SemitonesToRatio(ratio);
      if (modulator_frequency > 0.5f) modulator_frequency = 0.5f;
      const size_t remaining = size - sample;
      carrier_increment.Retarget(carrier_frequency_, remaining);
      modulator_increment.Retarget(modulator_frequency, remaining);
      ++frequency_event_index;
    }
    while (event_index < event_count &&
           events[event_index].sample_offset == sample) {
      TriggerInternalEnvelope();
      ++event_index;
    }""", "FMVoice sample frequency/trigger dispatch")

wrapper = """bool FMVoice::ProcessWithTriggerEvents(
    const float* in, float* out, float* aux, size_t size,
    const FMVoiceTriggerEvent* events, size_t event_count) {
  return ProcessWithFrequencyAndTriggerEvents(
      in, out, aux, size, events, event_count, NULL, 0);
}
"""
source = once(source, "\n}  // namespace rings", "\n" + wrapper + "}  // namespace rings", "FMVoice trigger compatibility wrapper")

header_path.write_text(header)
source_path.write_text(source)
print("Applied FMVoice continuous frequency and trigger event cursor.")
