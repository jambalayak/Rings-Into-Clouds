#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Reset FMVoice feedback memory on each fresh DSP initialization."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
SOURCE = RINGS_DSP / "fm_voice.cc"

source = SOURCE.read_text()
start = source.find("void FMVoice::Init(")
if start < 0:
    raise SystemExit("missing pinned FMVoice::Init()")
brace = source.find("{", start)
if brace < 0:
    raise SystemExit("missing FMVoice::Init() body")
depth = 0
end = -1
for index in range(brace, len(source)):
    if source[index] == "{":
        depth += 1
    elif source[index] == "}":
        depth -= 1
        if depth == 0:
            end = index
            break
if end < 0:
    raise SystemExit("unterminated FMVoice::Init()")
body = source[brace + 1:end]
assignment = "previous_sample_ = 0.0f;"
if assignment in body:
    print("FMVoice Init previous_sample reset already present")
else:
    source = source[:brace + 1] + "\n  " + assignment + source[brace + 1:]
    SOURCE.write_text(source)
    print("Applied FMVoice Init previous_sample reset to generated source")
