#!/usr/bin/env python3
"""Add sample-positioned FMVoice frequency events using the stock Process loop."""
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

def extract_function(text, signature):
    start = text.find(signature)
    if start < 0:
        raise SystemExit("missing function: " + signature)
    brace = text.find("{", start)
    if brace < 0:
        raise SystemExit("missing function body: " + signature)
    depth = 0
    for end in range(brace, len(text)):
        if text[end] == "{":
            depth += 1
        elif text[end] == "}":
            depth -= 1
            if depth == 0:
                return start, end + 1, text[start:end + 1]
    raise SystemExit("unterminated function: " + signature)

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

# Build the combined cursor from the unmodified upstream Process implementation.
# Keeping its original while(size--) loop and pointer increments preserves the
# no-event sample path exactly; only bounded event checks are inserted per sample.
_, _, original_process = extract_function(
    source, "void FMVoice::Process(const float* in, float* out, float* aux, size_t size)")
combined = original_process.replace(
    "void FMVoice::Process(const float* in, float* out, float* aux, size_t size)",
    """bool FMVoice::ProcessWithFrequencyAndTriggerEvents(
    const float* in, float* out, float* aux, size_t size,
    const FMVoiceTriggerEvent* trigger_events, size_t trigger_event_count,
    const FMVoiceFrequencyEvent* frequency_events,
    size_t frequency_event_count)""", 1)

open_brace = combined.find("{")
validation = """
  const size_t block_size = size;
  if ((trigger_event_count && !trigger_events) ||
      (frequency_event_count && !frequency_events) ||
      trigger_event_count > block_size ||
      frequency_event_count > block_size) return false;
  uint16_t previous_trigger_offset = 0;
  for (size_t i = 0; i < trigger_event_count; ++i) {
    if (trigger_events[i].sample_offset >= block_size ||
        (i && trigger_events[i].sample_offset < previous_trigger_offset))
      return false;
    previous_trigger_offset = trigger_events[i].sample_offset;
  }
  uint16_t previous_frequency_offset = 0;
  for (size_t i = 0; i < frequency_event_count; ++i) {
    if (frequency_events[i].sample_offset >= block_size ||
        (i && frequency_events[i].sample_offset <= previous_frequency_offset) ||
        !(frequency_events[i].frequency > 0.0f &&
          frequency_events[i].frequency < 0.49f) ||
        !(frequency_events[i].glide >= 0.0f &&
          frequency_events[i].glide <= 1.0f)) return false;
    previous_frequency_offset = frequency_events[i].sample_offset;
  }
  size_t trigger_event_index = 0;
  size_t frequency_event_index = 0;
  size_t sample_index = 0;
"""
combined = combined[:open_brace + 1] + validation + combined[open_brace + 1:]

loop_anchor = "  while (size--) {"
if combined.count(loop_anchor) != 1:
    raise SystemExit("expected one stock FMVoice Process sample loop")
loop_events = """  while (size--) {
    while (frequency_event_index < frequency_event_count &&
           frequency_events[frequency_event_index].sample_offset == sample_index) {
      const FMVoiceFrequencyEvent& event =
          frequency_events[frequency_event_index];
      // Part seeds the voice with the sample-zero pitch before entering
      // this cursor. Re-applying that identical anchor would restart the
      // interpolator and perturb the stock render path by rounding alone.
      // Consume it without retargeting; real sample-zero changes still apply.
      if (sample_index != 0u || event.frequency != carrier_frequency_) {
        carrier_frequency_ += event.glide *
            (event.frequency - carrier_frequency_);
        modulator_frequency = carrier_frequency_ * SemitonesToRatio(ratio);
        if (modulator_frequency > 0.5f) modulator_frequency = 0.5f;
        const size_t remaining = size + 1u;
        carrier_increment.Retarget(carrier_frequency_, remaining);
        modulator_increment.Retarget(modulator_frequency, remaining);
      }
      ++frequency_event_index;
    }
    while (trigger_event_index < trigger_event_count &&
           trigger_events[trigger_event_index].sample_offset == sample_index) {
      TriggerInternalEnvelope();
      ++trigger_event_index;
    }
    ++sample_index;"""
combined = combined.replace(loop_anchor, loop_events, 1)
combined = combined[:-1] + "  return true;\n}"

# Replace the old duplicated trigger loop with a compatibility wrapper.
_, _, old_trigger_method = extract_function(
    source, "bool FMVoice::ProcessWithTriggerEvents(")
wrapper = """bool FMVoice::ProcessWithTriggerEvents(
    const float* in, float* out, float* aux, size_t size,
    const FMVoiceTriggerEvent* events, size_t event_count) {
  return ProcessWithFrequencyAndTriggerEvents(
      in, out, aux, size, events, event_count, NULL, 0);
}"""
source = source.replace(old_trigger_method, combined + "\n\n" + wrapper, 1)

source = once(source, """  carrier_phase_ = 0;
  modulator_phase_ = 0;
  gain_ = 0.0f;""", """  carrier_phase_ = 0;
  modulator_phase_ = 0;
  previous_sample_ = 0.0f;
  gain_ = 0.0f;""", "FMVoice previous sample initialization")

header_path.write_text(header)
source_path.write_text(source)
print("Applied FMVoice frequency/trigger cursor over the stock sample loop.")
