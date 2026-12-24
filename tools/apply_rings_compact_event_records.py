#!/usr/bin/env python3
"""Compact sample-positioned Rings DSP event records without changing Plucker cutoff semantics."""
from pathlib import Path
import os
ROOT = Path(__file__).resolve().parents[1]
D = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
def once(s, a, b, label):
    if s.count(a) != 1: raise SystemExit("unexpected " + label + " anchor")
    return s.replace(a, b, 1)
p=D/"resonator.h"; s=p.read_text()
a="""  struct FrequencyEvent {
    size_t sample_offset;
    float frequency;
    uint8_t reset;
  };"""
b="""  struct FrequencyEvent {
    float frequency;
    uint16_t sample_offset;
    uint8_t reset;
  };"""
if b not in s:s=once(s,a,b,"Modal frequency event")
p.write_text(s)
p=D/"resonator.cc"; s=p.read_text()
a="  const FrequencyEvent event = {event_offset, event_frequency, 0u};"
b="""  if (event_offset > 0xffffu) return false;
  const FrequencyEvent event = {
      event_frequency, static_cast<uint16_t>(event_offset), 0u};"""
if b not in s:s=once(s,a,b,"Modal event initializer")
p.write_text(s)
p=D/"fm_voice.h"; s=p.read_text()
a="""struct FMVoicePitchEvent {
  uint16_t sample_offset;
  float normalized_frequency;
  uint8_t trigger;
  uint8_t reset;
};"""
b="""struct FMVoicePitchEvent {
  float normalized_frequency;
  uint16_t sample_offset;
  uint8_t trigger;
  uint8_t reset;
};"""
if b not in s:s=once(s,a,b,"FM Voice event")
p.write_text(s)
p=D/"string.h"; s=p.read_text()
a="""  struct FrequencyEvent {
    size_t sample_offset;
    float frequency;
    uint8_t reset;
  };"""
b="""  struct FrequencyEvent {
    float frequency;
    uint16_t sample_offset;
    uint8_t reset;
  };"""
if b not in s:s=once(s,a,b,"String frequency event")
p.write_text(s)
p=D/"plucker.h"; s=p.read_text()
a="""struct PluckerTriggerEvent {
  uint16_t sample_offset;
  float frequency;
  float cutoff;
  float position;
  uint8_t reset;
};"""
b="""struct PluckerTriggerEvent {
  float frequency;
  uint16_t sample_offset;
  uint8_t reset;
};"""
if b not in s:s=once(s,a,b,"Plucker event")
a="""  bool ProcessWithTriggerEvents(float* out, size_t size,
      const PluckerTriggerEvent* events, size_t event_count) {
    if (event_count && (!events || !size)) return false;
    uint16_t previous = 0;
    for (size_t i = 0; i < event_count; ++i) {
      const PluckerTriggerEvent& e = events[i];
      if (e.sample_offset >= size || (i && e.sample_offset < previous) ||
          !isfinite(e.frequency) || e.frequency <= 0.0f ||
          !isfinite(e.cutoff) || e.cutoff < 0.0f ||
          !isfinite(e.position) || e.position < 0.0f ||
          e.position > 1.0f || e.reset > 1u) return false;
      previous = e.sample_offset;
    }
    if (!event_count) { Process(out, size); return true; }

    // Render each uninterrupted parameter span through the original block
    // SVF path. This preserves its exact state update and floating-point order.
    size_t position = 0;
    size_t cursor = 0;
    const auto render_span = [&](size_t begin, size_t end) {
      const float gain = comb_filter_gain_;
      const float delay = comb_filter_period_;
      for (size_t sample = begin; sample < end; ++sample) {
        float noise = 0.0f;
        if (remaining_samples_) {
          noise = 2.0f * stmlib::Random::GetFloat() - 1.0f;
          --remaining_samples_;
        }
        out[sample] = noise + gain * comb_filter_.Read(delay);
        comb_filter_.Write(out[sample]);
      }
      if (end > begin) {
        svf_.Process<stmlib::FILTER_MODE_LOW_PASS>(
            out + begin, out + begin, end - begin);
      }
    };

    while (cursor < event_count) {
      const size_t offset = events[cursor].sample_offset;
      render_span(position, offset);
      while (cursor < event_count &&
             events[cursor].sample_offset == offset) {
        const PluckerTriggerEvent& e = events[cursor++];
        if (e.reset) ResetState();
        Trigger(e.frequency, e.cutoff, e.position);
      }
      position = offset;
    }
    render_span(position, size);
    return true;
  }"""
b="""  bool ProcessWithTriggerEvents(float* out, size_t size,
      const PluckerTriggerEvent* events, size_t event_count,
      float cutoff_ratio, float position) {
    if (event_count && (!events || !size)) return false;
    if (!event_count) { Process(out, size); return true; }
    if (!isfinite(cutoff_ratio) || cutoff_ratio <= 0.0f ||
        !isfinite(position) || position < 0.0f || position > 1.0f)
      return false;
    uint16_t previous = 0;
    for (size_t i = 0; i < event_count; ++i) {
      const PluckerTriggerEvent& e = events[i];
      if (e.sample_offset >= size || (i && e.sample_offset < previous) ||
          !isfinite(e.frequency) || e.frequency <= 0.0f || e.reset > 1u)
        return false;
      previous = e.sample_offset;
    }
    // The patch cutoff ratio and lane Position are constant for this chunk.
    // Derive each trigger's cutoff from its own frequency at the event sample.
    size_t position_in_block = 0;
    size_t cursor = 0;
    const auto render_span = [&](size_t begin, size_t end) {
      const float gain = comb_filter_gain_;
      const float delay = comb_filter_period_;
      for (size_t sample = begin; sample < end; ++sample) {
        float noise = 0.0f;
        if (remaining_samples_) {
          noise = 2.0f * stmlib::Random::GetFloat() - 1.0f;
          --remaining_samples_;
        }
        out[sample] = noise + gain * comb_filter_.Read(delay);
        comb_filter_.Write(out[sample]);
      }
      if (end > begin) {
        svf_.Process<stmlib::FILTER_MODE_LOW_PASS>(
            out + begin, out + begin, end - begin);
      }
    };
    while (cursor < event_count) {
      const size_t offset = events[cursor].sample_offset;
      render_span(position_in_block, offset);
      while (cursor < event_count && events[cursor].sample_offset == offset) {
        const PluckerTriggerEvent& e = events[cursor++];
        if (e.reset) ResetState();
        const float event_cutoff = std::min(e.frequency * cutoff_ratio, 0.499f);
        Trigger(e.frequency, event_cutoff * 8.0f, position);
      }
      position_in_block = offset;
    }
    render_span(position_in_block, size);
    return true;
  }"""
if b not in s:s=once(s,a,b,"Plucker event cursor")
p.write_text(s)
p=D/"part.cc"; s=p.read_text()
old_helper="""        events[i].sample_offset = trigger_events[i].sample_offset;
        events[i].frequency = frequency;
        events[i].cutoff = filter_cutoff * 8.0f;
        events[i].position = patch.position;
        events[i].reset = 0u;
      }
      plucker_[voice].ProcessWithTriggerEvents(
          noise_burst_buffer_, size, events, trigger_event_count);"""
new_helper="""        events[i].frequency = frequency;
        events[i].sample_offset = trigger_events[i].sample_offset;
        events[i].reset = 0u;
      }
      const float cutoff_ratio = SemitonesToRatio(
          (patch.brightness * (2.0f - patch.brightness) - 0.5f) * 96.0f);
      plucker_[voice].ProcessWithTriggerEvents(
          noise_burst_buffer_, size, events, trigger_event_count,
          cutoff_ratio, patch.position);"""
legacy_helper = """        events[i].sample_offset = trigger_events[i].sample_offset;
        events[i].frequency = frequency;
        events[i].cutoff = filter_cutoff * 8.0f;
        events[i].position = patch.position;
      }
      plucker_[voice].ProcessWithTriggerEvents(
          noise_burst_buffer_, size, events, trigger_event_count);"""
if "events[i].position = patch.position;" in s:
    if old_helper in s:
        s=once(s,old_helper,new_helper,"legacy Strummer helper with reset field")
    elif legacy_helper in s:
        s=once(s,legacy_helper,new_helper,"legacy Strummer helper without reset field")
    else:
        raise SystemExit("unexpected legacy Strummer helper variant")
p.write_text(s)
p=D/"part.h"; s=p.read_text()
a="namespace rings {"
b="""namespace rings {

// Compact sample-positioned records bound the Part event workspace.
static_assert(sizeof(Resonator::FrequencyEvent) == 8,
              "Modal frequency events must remain eight bytes");
static_assert(sizeof(FMVoicePitchEvent) == 8,
              "FM Voice pitch events must remain eight bytes");
static_assert(sizeof(String::FrequencyEvent) == 8,
              "String frequency events must remain eight bytes");
static_assert(sizeof(PluckerTriggerEvent) == 8,
              "Plucker trigger events must remain eight bytes");"""
if "Compact sample-positioned records bound" not in s:s=once(s,a,b,"Part event size assertions")
p.write_text(s)
print("Rings event records compacted: Modal/FM/String 8B, Plucker 12B.")
