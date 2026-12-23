#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add host-observable per-lane peak diagnostics without changing DSP scratch layout."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
HEADER = DSP / "part.h"
SOURCE = DSP / "part.cc"
header = HEADER.read_text()
source = SOURCE.read_text()

getter = """  inline float voice_peak(int32_t voice) const {
    return voice >= 0 && voice < kMaxPolyphony ? voice_peak_[voice] : 0.0f;
  }"""
if "voice_peak(int32_t voice) const" not in header:
    anchor = "  inline int32_t polyphony() const { return polyphony_; }"
    if header.count(anchor) != 1:
        raise SystemExit("unexpected Part polyphony accessor anchor")
    header = header.replace(anchor, anchor + "\n" + getter, 1)
if "float voice_peak_[kMaxPolyphony];" not in header:
    anchor = "  float aux_buffer_[kMaxBlockSize];"
    if header.count(anchor) != 1:
        raise SystemExit("unexpected Part output buffer anchor")
    header = header.replace(anchor, anchor + "\n  float voice_peak_[kMaxPolyphony];", 1)

reset_anchor = "  // Copy inputs to outputs when bypass mode is enabled."
if "voice_peak_[voice] = 0.0f;" not in source:
    if source.count(reset_anchor) != 1:
        raise SystemExit("unexpected Part::Process entry anchor")
    source = source.replace(
        reset_anchor,
        "  for (int32_t voice = 0; voice < kMaxPolyphony; ++voice) {\n"
        "    voice_peak_[voice] = 0.0f;\n"
        "  }\n\n" + reset_anchor, 1)

render_anchor = "    if (polyphony_ == 1) {"
if "voice_peak_[voice] = voice_peak;" not in source:
    if source.count(render_anchor) != 1:
        raise SystemExit("unexpected per-voice output accumulation anchor")
    measurement = (
        "    float voice_peak = 0.0f;\n"
        "    for (size_t i = 0; i < size; ++i) {\n"
        "      float a = out_buffer_[i];\n"
        "      float b = aux_buffer_[i];\n"
        "      if (a < 0.0f) a = -a;\n"
        "      if (b < 0.0f) b = -b;\n"
        "      if (a > voice_peak) voice_peak = a;\n"
        "      if (b > voice_peak) voice_peak = b;\n"
        "    }\n"
        "    voice_peak_[voice] = voice_peak;\n\n")
    source = source.replace(render_anchor, measurement + render_anchor, 1)

HEADER.write_text(header)
SOURCE.write_text(source)
print("Added host-only per-lane peak diagnostics without changing renderer scratch buffers.")
