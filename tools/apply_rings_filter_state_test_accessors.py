#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add read-only filter-state accessors to a generated Rings host-test checkout.

This intentionally patches only the copied stmlib filter.h under STMLIB_DSP_ROOT.
It never edits the pinned third_party submodule or target/production source tree.
"""
from pathlib import Path
import os

stmlib_root = os.environ.get("STMLIB_DSP_ROOT")
if not stmlib_root:
    raise SystemExit("set STMLIB_DSP_ROOT to the generated host-test stmlib/dsp copy")
filter_header = Path(stmlib_root) / "filter.h"
if not filter_header.is_file():
    raise SystemExit("missing generated stmlib filter.h: " + str(filter_header))

source = filter_header.read_text()
accessors = (
    "HostPreviousInput",
    "HostPreviousOutput",
    "HostState",
    "HostState1",
    "HostState2",
    "HostLowPassState",
    "HostBandPassState",
)
present = [name for name in accessors if name in source]
if len(present) == len(accessors):
    print("TEST-only filter-state accessors already present in generated host-test copy.")
    raise SystemExit(0)
if present:
    missing = [name for name in accessors if name not in source]
    raise SystemExit("partial filter-state accessor overlay detected; missing: " + ", ".join(missing))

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
