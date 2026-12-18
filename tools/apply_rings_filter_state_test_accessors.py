#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add read-only filter-state accessors to a generated Rings host-test checkout.

This intentionally patches only the copied stmlib filter.h under RINGS_DSP_ROOT.
It never edits the pinned third_party submodule or target/production source tree.
"""
from pathlib import Path
import os

root = Path(os.environ.get(
    "RINGS_DSP_ROOT",
    Path(__file__).resolve().parents[1] / "third_party/eurorack/rings/dsp"))
filter_header = root.parent.parent / "stmlib/dsp/filter.h"
if not filter_header.is_file():
    raise SystemExit("missing generated stmlib filter.h: " + str(filter_header))

source = filter_header.read_text()
if "HostState1" in source or "HostPreviousInput" in source:
    raise SystemExit("filter-state test accessors already applied")

def insert_before_private(text, class_name, accessor, label):
    start = text.find("class " + class_name + " {")
    if start < 0:
        raise SystemExit("missing " + label + " class")
    end = text.find("\n private:", start)
    if end < 0:
        raise SystemExit("missing private section in " + label)
    text = text[:end] + "\n#ifdef TEST\n" + accessor + "\n#endif\n" + text[end:]
    return text

source = insert_before_private(
    source, "DCBlocker",
    "  float HostPreviousInput() const { return x_; }\n"
    "  float HostPreviousOutput() const { return y_; }",
    "DCBlocker")
source = insert_before_private(
    source, "OnePole",
    "  float HostState() const { return state_; }",
    "OnePole")
source = insert_before_private(
    source, "Svf",
    "  float HostState1() const { return state_1_; }\n"
    "  float HostState2() const { return state_2_; }",
    "Svf")
source = insert_before_private(
    source, "NaiveSvf",
    "  float HostLowPassState() const { return lp_; }\n"
    "  float HostBandPassState() const { return bp_; }",
    "NaiveSvf")

filter_header.write_text(source)
print("Added TEST-only read-only filter-state accessors to generated host-test stmlib copy.")
