#!/usr/bin/env python3
"""Add a product-only Rings initialiser that deliberately omits unused reverb storage."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PART_H = ROOT / "third_party/eurorack/rings/dsp/part.h"
PART_CC = ROOT / "third_party/eurorack/rings/dsp/part.cc"
header = PART_H.read_text()
implementation = PART_CC.read_text()

if "InitWithoutReverb" in header or "Part::InitInternal(" in implementation:
    raise SystemExit("product Rings initialisation overlay appears to be already applied")

def once(source, old, new, label):
    count = source.count(old)
    if count != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return source.replace(old, new, 1)

header = once(
    header,
    "  void Init(uint16_t* reverb_buffer);\n",
    "  void Init(uint16_t* reverb_buffer);\n"
    "  // Product path: the five supported models never access the legacy reverb.\n"
    "  void InitWithoutReverb();\n",
    "public initialiser declaration")
header = once(
    header,
    " private:\n  void ConfigureResonators();\n",
    " private:\n"
    "  void InitInternal(uint16_t* reverb_buffer, bool initialise_reverb);\n"
    "  void ConfigureResonators();\n",
    "private initialiser declaration")
implementation = once(
    implementation,
    "void Part::Init(uint16_t* reverb_buffer) {\n",
    "void Part::Init(uint16_t* reverb_buffer) {\n"
    "  InitInternal(reverb_buffer, true);\n"
    "}\n\n"
    "void Part::InitWithoutReverb() {\n"
    "  InitInternal(0, false);\n"
    "}\n\n"
    "void Part::InitInternal(uint16_t* reverb_buffer, bool initialise_reverb) {\n",
    "initialiser implementation")
implementation = once(
    implementation,
    "  reverb_.Init(reverb_buffer);\n",
    "  if (initialise_reverb) {\n"
    "    reverb_.Init(reverb_buffer);\n"
    "  }\n",
    "reverb initialisation")
PART_H.write_text(header)
PART_CC.write_text(implementation)
