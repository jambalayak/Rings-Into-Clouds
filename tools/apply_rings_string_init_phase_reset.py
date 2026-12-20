#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Initialize Rings String low-frequency resampler phase on DSP reset."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
SOURCE = RINGS_DSP / "string.cc"

source = SOURCE.read_text()
start = source.find("void String::Init(")
if start < 0:
    raise SystemExit("missing pinned String::Init()")
brace = source.find("{", start)
if brace < 0:
    raise SystemExit("missing String::Init() body")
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
    raise SystemExit("unterminated String::Init()")
body = source[brace + 1:end]
assignment = "src_phase_ = 1.0f;"
if assignment in body:
    print("String Init source-phase reset already present")
else:
    source = source[:brace + 1] + "\n  " + assignment + source[brace + 1:]
    SOURCE.write_text(source)
    print("Applied String Init source-phase reset to generated source")
