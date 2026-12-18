#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Create an isolated generated Rings/stmlib tree with TEST-only drain probes."""
from pathlib import Path
import os
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
EURORACK = ROOT / "third_party/eurorack"
STMLIB = EURORACK / "stmlib"
EXPECTED_EURORACK = "08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4"
EXPECTED_STMLIB = "e3bd7c9cc00e4364166f9905c0509b6ffd0535ec"
DEST_VALUE = os.environ.get("RINGS_HOST_ROOT")
if not DEST_VALUE:
    raise SystemExit("set RINGS_HOST_ROOT to a fresh generated host-test directory")
DEST = Path(DEST_VALUE)

def revision(path):
    return subprocess.check_output(["git", "-C", str(path), "rev-parse", "HEAD"],
                                   text=True).strip()

if revision(EURORACK) != EXPECTED_EURORACK:
    raise SystemExit("unexpected pinned eurorack revision")
if revision(STMLIB) != EXPECTED_STMLIB:
    raise SystemExit("unexpected pinned stmlib revision")
if DEST.exists() and any(DEST.iterdir()):
    raise SystemExit("RINGS_HOST_ROOT must be empty; refusing to overwrite generated files")
DEST.mkdir(parents=True, exist_ok=True)
(DEST / "rings").mkdir()
(DEST / "stmlib").mkdir()
shutil.copytree(EURORACK / "rings/dsp", DEST / "rings/dsp")
shutil.copytree(STMLIB / "dsp", DEST / "stmlib/dsp")

def add_accessor(path, class_name, accessor, required_anchor, label):
    source = path.read_text()
    if accessor.split("(")[0].split()[-1] in source:
        print(label + " accessor already present in generated copy")
        return
    start = source.find("class " + class_name + " {")
    if start < 0:
        raise SystemExit("missing " + label + " class")
    pos = source.find(required_anchor, start)
    if pos < 0:
        raise SystemExit("missing " + label + " insertion anchor")
    source = source[:pos] + "\n#ifdef TEST\n" + accessor + "\n#endif\n" + source[pos:]
    path.write_text(source)

add_accessor(
    DEST / "stmlib/dsp/delay_line.h", "DelayLine",
    "  double HostSumSquares() const {\n"
    "    double sum = 0.0;\n"
    "    for (size_t i = 0; i < max_delay; ++i) {\n"
    "      const double sample = static_cast<double>(line_[i]);\n"
    "      sum += sample * sample;\n"
    "    }\n"
    "    return sum;\n"
    "  }",
    "\n private:", "DelayLine")
add_accessor(
    DEST / "rings/dsp/string.h", "String",
    "  double HostMainDelaySumSquares() const { return string_.HostSumSquares(); }\\n"
    "  double HostStiffnessDelaySumSquares() const { return stretch_.HostSumSquares(); }",
    "\\n private:", "String")
add_accessor(
    DEST / "rings/dsp/plucker.h", "Plucker",
    "  size_t HostRemainingSamples() const { return remaining_samples_; }\n"
    "  double HostCombSumSquares() const { return comb_filter_.HostSumSquares(); }",
    "\n private:", "Plucker")
print("Generated isolated Rings/stmlib host tree with TEST-only Plucker drain probes.")
