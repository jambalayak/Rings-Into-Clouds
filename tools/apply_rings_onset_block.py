#!/usr/bin/env python3
"""Expand pinned Rings onset scratch buffers to the rate adapter's full block bound."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
HEADER = RINGS_DSP / "onset_detector.h"
source = HEADER.read_text()

if "kMaxOnsetBlockSize" in source:
    raise SystemExit("onset block-size overlay appears to be already applied")

def once(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return text.replace(old, new, 1)

source = once(
    source,
    "namespace rings {\n",
    "namespace rings {\n\n"
    "// Must cover the maximum converted block emitted by the FM-1 -> Rings\n"
    "// rate adapter. Part remains independently limited to 24 samples.\n"
    "static const size_t kMaxOnsetBlockSize = 141;\n",
    "namespace declaration")
source = once(
    source,
    "  bool Process(const float* samples, size_t size) {\n"
    "    // Automatic gain control.\n",
    "  bool Process(const float* samples, size_t size) {\n"
    "    // Reject oversized blocks before touching filter or detector state.\n"
    "    if (size > kMaxOnsetBlockSize) return false;\n"
    "    // Automatic gain control.\n",
    "onset process bound")
source = once(
    source,
    "  float bands_[3][32];\n",
    "  float bands_[3][kMaxOnsetBlockSize];\n",
    "onset scratch extent")
HEADER.write_text(source)
