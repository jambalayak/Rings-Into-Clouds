#!/usr/bin/env python3
"""Generate one wrapper per original DSP compilation unit; never edit upstream."""
from pathlib import Path
import subprocess
HERE = Path(__file__).resolve().parent
EUR = HERE.parents[1] / "third_party" / "eurorack"
for path, expected in [(EUR, "08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4"),
                       (EUR / "stmlib", "e3bd7c9cc00e4364166f9905c0509b6ffd0535ec")]:
    actual = subprocess.check_output(["git", "-C", str(path), "rev-parse", "HEAD"], text=True).strip()
    if actual != expected or subprocess.check_output(["git", "-C", str(path), "status", "--porcelain"], text=True).strip():
        raise SystemExit(f"Expected clean pinned DSP checkout: {path} ({expected})")
sources = ["rings/dsp/part.cc", "rings/dsp/string.cc", "rings/dsp/resonator.cc",
           "rings/dsp/fm_voice.cc", "rings/resources.cc", "stmlib/dsp/atan.cc",
           "stmlib/dsp/units.cc", "stmlib/utils/random.cc"]
out = HERE / "units"
out.mkdir(exist_ok=True)
wanted = {src.replace("/", "_"): '#include "' + src + '"\n' for src in sources}
for old in out.glob("*.cc"):
    if old.name not in wanted:
        raise SystemExit(f"Unexpected generated source: {old}")
for name, content in wanted.items():
    (out / name).write_text(content)
