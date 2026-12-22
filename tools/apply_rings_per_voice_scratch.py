#!/usr/bin/env python3
"""Generate lane-local persistent sympathetic-feedback scratch in Rings Part."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get(
    "RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
PART_H = RINGS_DSP / "part.h"
PART_CC = RINGS_DSP / "part.cc"
header = PART_H.read_text()
source = PART_CC.read_text()

def once(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return text.replace(old, new, 1)

# String zero's feedback excites the other strings in its own lane. It is
# persistent DSP state and must never be shared by independently owned notes.
# resonator_input_ and noise_burst_buffer_ are transient: Part processes lanes
# serially, so those work buffers can be reused without aliasing live state.
header = once(header,
    "  float sympathetic_resonator_input_[kMaxBlockSize];",
    "  float sympathetic_resonator_input_[kMaxPolyphony][kMaxBlockSize];",
    "lane-local sympathetic feedback storage")
header = once(header,
    "  inline bool bypass() const { return bypass_; }\\n",
    """#ifdef TEST
  void HostCopySympatheticFeedback(int32_t voice, float* destination,
                                   size_t size) const {
    for (size_t i = 0; i < size; ++i) {
      destination[i] = sympathetic_resonator_input_[voice][i];
    }
  }
#endif
  inline bool bypass() const { return bypass_; }
""",
    "sympathetic feedback host accessor")
source = once(source,
    "input = sympathetic_resonator_input_;",
    "input = sympathetic_resonator_input_[voice];",
    "lane-local sympathetic input")
source = once(source,
    "sympathetic_resonator_input_[i] = gain * sum;",
    "sympathetic_resonator_input_[voice][i] = gain * sum;",
    "lane-local sympathetic feedback write")

PART_H.write_text(header)
PART_CC.write_text(source)
print("Generated four independent persistent sympathetic-feedback scratch lanes.")
