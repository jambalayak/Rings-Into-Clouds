#!/usr/bin/env python3
"""Give every Rings voice independent working buffers without splitting its DSP clock."""
from pathlib import Path
import os
import re

ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get(
    "RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
HEADER = RINGS_DSP / "part.h"
SOURCE = RINGS_DSP / "part.cc"
header = HEADER.read_text()
source = SOURCE.read_text()

# Reset meters before bypass/early returns, preventing stale observations.
process_anchor = "  // Copy inputs to outputs when bypass mode is enabled."
if "voice_peak_[voice] = 0.0f;" not in source:
    if source.count(process_anchor) != 1:
        raise SystemExit("unexpected Part::Process entry anchor")
    source = source.replace(
        process_anchor,
        "  for (int32_t voice = 0; voice < kMaxPolyphony; ++voice) {\\n"
        "    voice_peak_[voice] = 0.0f;\\n"
        "  }\\n\\n" + process_anchor, 1)

# Measure both native output legs before this voice is folded into OUT/AUX.
render_anchor = "    if (polyphony_ == 1) {"
measurement = (
    "    float voice_peak = 0.0f;\\n"
    "    for (size_t i = 0; i < size; ++i) {\\n"
    "      float a = out_buffer_[voice][i];\\n"
    "      float b = aux_buffer_[voice][i];\\n"
    "      if (a < 0.0f) a = -a;\\n"
    "      if (b < 0.0f) b = -b;\\n"
    "      if (a > voice_peak) voice_peak = a;\\n"
    "      if (b > voice_peak) voice_peak = b;\\n"
    "    }\\n"
    "    voice_peak_[voice] = voice_peak;\\n\\n")
if "voice_peak_[voice] = voice_peak;" not in source:
    if source.count(render_anchor) != 1:
        raise SystemExit("unexpected per-voice output accumulation anchor")
    source = source.replace(render_anchor, measurement + render_anchor, 1)

if "resonator_input_[kMaxPolyphony][kMaxBlockSize]" in header:
    raise SystemExit("per-voice scratch overlay already applied")

buffers = (
    "resonator_input_",
    "sympathetic_resonator_input_",
    "noise_burst_buffer_",
    "out_buffer_",
    "aux_buffer_",
)
# Add a read-only peak observer at the per-voice output boundary.
getter = "  inline float voice_peak(int32_t voice) const {\\n    return voice >= 0 && voice < kMaxPolyphony ? voice_peak_[voice] : 0.0f;\\n  }"
if "voice_peak(int32_t voice) const" not in header:
    accessor = "  inline int32_t polyphony() const { return polyphony_; }"
    if header.count(accessor) != 1:
        raise SystemExit("unexpected Part polyphony accessor anchor")
    header = header.replace(accessor, accessor + "\\n" + getter, 1)
if "float voice_peak_[kMaxPolyphony];" not in header:
    output_buffer = "  float aux_buffer_[kMaxBlockSize];"
    if header.count(output_buffer) != 1:
        raise SystemExit("unexpected Part output buffer anchor")
    header = header.replace(output_buffer, output_buffer + "\\n  float voice_peak_[kMaxPolyphony];", 1)

for name in buffers:
    old = "float " + name + "[kMaxBlockSize];"
    new = "float " + name + "[kMaxPolyphony][kMaxBlockSize];"
    if header.count(old) != 1:
        raise SystemExit("unexpected declaration count for " + name)
    header = header.replace(old, new, 1)

# Some earlier project overlays already added a voice index to selected
# accesses. Add it only where absent, including before sample-index brackets.
for name in buffers:
    if source.count(name) == 0:
        raise SystemExit("missing source use for " + name)
    source = re.sub(
        r"\b" + re.escape(name) + r"\b(?!\[voice\])",
        name + "[voice]",
        source)

HEADER.write_text(header)
SOURCE.write_text(source)
print("Rings scratch buffers are now voice-local; DSP processing remains full-block.")
