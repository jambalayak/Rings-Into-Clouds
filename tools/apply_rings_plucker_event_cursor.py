#!/usr/bin/env python3
"""Apply the project-owned sample-positioned Plucker trigger overlay."""
from pathlib import Path
import os
ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
HEADER = RINGS_DSP / "plucker.h"
source = HEADER.read_text()
if "ProcessWithTriggerEvents(" in source:
    raise SystemExit("Plucker event cursor overlay already applied")
def once(text, old, new, label):
    if text.count(old) != 1:
        raise SystemExit("unexpected " + label + " anchor count")
    return text.replace(old, new, 1)
source = once(source, "#include <algorithm>\n",
               "#include <algorithm>\n#include <cmath>\n", "cmath")
source = source.replace("Process<FILTER_MODE_LOW_PASS>", "Process<stmlib::FILTER_MODE_LOW_PASS>")
source = source.replace("FREQUENCY_DIRTY", "stmlib::FREQUENCY_DIRTY")
source = source.replace("Random::GetFloat()", "stmlib::Random::GetFloat()")
source = once(source, "class Plucker {\n",
"""struct PluckerTriggerEvent {
  uint16_t sample_offset;
  float frequency;
  float cutoff;
  float position;
};

class Plucker {
""", "event type")
method = """
  bool ProcessWithTriggerEvents(float* out, size_t size,
      const PluckerTriggerEvent* events, size_t event_count) {
    if (event_count && (!events || !size)) return false;
    uint16_t previous = 0;
    for (size_t i = 0; i < event_count; ++i) {
      const PluckerTriggerEvent& e = events[i];
      if (e.sample_offset >= size || (i && e.sample_offset < previous) ||
          !std::isfinite(e.frequency) || e.frequency <= 0.0f ||
          !std::isfinite(e.cutoff) || e.cutoff < 0.0f ||
          !std::isfinite(e.position) || e.position < 0.0f ||
          e.position > 1.0f) return false;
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
        Trigger(e.frequency, e.cutoff, e.position);
      }
      position = offset;
    }
    render_span(position, size);
    return true;
  }
"""
source = once(source, "\n private:\n  stmlib::Svf svf_;",
               "\n" + method + "\n private:\n  stmlib::Svf svf_;",
               "private section")
HEADER.write_text(source)
