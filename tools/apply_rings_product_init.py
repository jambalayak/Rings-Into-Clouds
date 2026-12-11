#!/usr/bin/env python3
"""Apply the same five-model/no-Reverb Rings source overlay used by target diagnostics."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PART_H = ROOT / "third_party/eurorack/rings/dsp/part.h"
PART_CC = ROOT / "third_party/eurorack/rings/dsp/part.cc"
header = PART_H.read_text()
implementation = PART_CC.read_text()

if "RESONATOR_MODEL_STRING_AND_REVERB" not in header or "Reverb reverb_;" not in header:
    raise SystemExit("expected pristine pinned six-model Rings Part source")
def once(source, old, new, label):
    count = source.count(old)
    if count != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return source.replace(old, new, 1)

for line in (
    '#include "rings/dsp/fx/reverb.h"',
    "  RESONATOR_MODEL_STRING_AND_REVERB,",
    "  Reverb reverb_;",
):
    if line not in header.splitlines():
        raise SystemExit("expected upstream Rings Part header line not found: " + line)
header = "\n".join(line for line in header.splitlines()
                   if line not in (
                       '#include "rings/dsp/fx/reverb.h"',
                       "  RESONATOR_MODEL_STRING_AND_REVERB,",
                       "  Reverb reverb_;",
                   )) + "\n"
header = once(header, "  void Init(uint16_t* reverb_buffer);", "  void Init();",
              "product Init declaration")

implementation = once(
    implementation,
    "void Part::Init(uint16_t* reverb_buffer) {",
    "void Part::Init() {",
    "product Init definition")
lines = implementation.splitlines()
lines = [line for line in lines if line.strip() not in (
    "reverb_.Init(reverb_buffer);",
    "case RESONATOR_MODEL_STRING_AND_REVERB:",
    "1.4f,  // RESONATOR_MODEL_STRING_AND_REVERB",
)]
implementation = "\n".join(lines) + "\n"
old_dispersion = (
    "bool has_dispersion = model_ == RESONATOR_MODEL_STRING || " + chr(92) +
    "\n              model_ == RESONATOR_MODEL_STRING_AND_REVERB;"
)
implementation = once(implementation, old_dispersion,
                      "bool has_dispersion = model_ == RESONATOR_MODEL_STRING;",
                      "String dispersion selector")
damping = (
    "    if (model_ == RESONATOR_MODEL_STRING_AND_REVERB) {\n"
    "      damping *= (2.0f - damping);\n"
    "    }\n"
)
implementation = once(implementation, damping, "", "legacy damping branch")
reverb = """  if (model_ == RESONATOR_MODEL_STRING_AND_REVERB) {
    for (size_t i = 0; i < size; ++i) {
      float l = out[i];
      float r = aux[i];
      out[i] = l * patch.position + (1.0f - patch.position) * r;
      aux[i] = r * patch.position + (1.0f - patch.position) * l;
    }
    reverb_.set_amount(0.1f + patch.damping * 0.5f);
    reverb_.set_diffusion(0.625f);
    reverb_.set_time(0.35f + 0.63f * patch.damping);
    reverb_.set_input_gain(0.2f);
    reverb_.set_lp(0.3f + patch.brightness * 0.6f);
    reverb_.Process(out, aux, size);
    for (size_t i = 0; i < size; ++i) {
      aux[i] = -aux[i];
    }
  }
"""
implementation = once(implementation, reverb, "", "legacy reverb processing block")
if "RESONATOR_MODEL_STRING_AND_REVERB" in implementation or "reverb_" in implementation:
    raise SystemExit("legacy Rings Reverb references remain in product source overlay")
PART_H.write_text(header)
PART_CC.write_text(implementation)
