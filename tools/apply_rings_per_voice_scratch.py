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

if "resonator_input_[kMaxPolyphony][kMaxBlockSize]" in header:
    raise SystemExit("per-voice scratch overlay already applied")

buffers = (
    "resonator_input_",
    "sympathetic_resonator_input_",
    "noise_burst_buffer_",
    "out_buffer_",
    "aux_buffer_",
)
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
        r"\\b" + re.escape(name) + r"\\b(?!\\[voice\\])",
        name + "[voice]",
        source)

HEADER.write_text(header)
SOURCE.write_text(source)
print("Rings scratch buffers are now voice-local; DSP processing remains full-block.")
