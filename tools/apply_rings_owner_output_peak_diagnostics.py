#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Expose final post-limiter stereo output peaks to host-only Rings tests."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
HEADER = DSP / "part.h"
SOURCE = DSP / "part.cc"
header = HEADER.read_text()
source = SOURCE.read_text()

def once(text, old, new, label):
    if text.count(old) != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(text.count(old)))
    return text.replace(old, new, 1)

accessors = """  float HostOutputPeakOut() const { return host_output_peak_out_; }
  float HostOutputPeakAux() const { return host_output_peak_aux_; }"""
guarded_accessors = "#ifdef TEST" + chr(10) + accessors + chr(10) + "#endif"
if accessors not in header:
    header = once(
        header,
        "  float HostOwnerNote(int32_t voice) const { return note_[voice]; }",
        """  float HostOwnerNote(int32_t voice) const { return note_[voice]; }
#ifdef TEST
  float HostOutputPeakOut() const { return host_output_peak_out_; }
  float HostOutputPeakAux() const { return host_output_peak_aux_; }
#endif""",
        "host output peak accessors")
elif guarded_accessors not in header:
    header = header.replace(accessors, guarded_accessors, 1)

members = """  float host_output_peak_out_;
  float host_output_peak_aux_;"""
guarded_members = "#ifdef TEST" + chr(10) + members + chr(10) + "#endif"
if members not in header:
    header = once(
        header,
        "  uint8_t host_owner_renderer_error_;",
        """  uint8_t host_owner_renderer_error_;
#ifdef TEST
  float host_output_peak_out_;
  float host_output_peak_aux_;
#endif""",
        "host output peak storage")
elif guarded_members not in header:
    header = header.replace(members, guarded_members, 1)

if guarded_accessors not in header or guarded_members not in header:
    raise SystemExit("host output peak declarations must be TEST-only")


if "host_output_peak_out_ = 0.0f;" not in source:
    source = once(
        source,
        "  owner_random_initialized_ = 0u;",
        """  owner_random_initialized_ = 0u;
#ifdef TEST
  host_output_peak_out_ = 0.0f;
  host_output_peak_aux_ = 0.0f;
#endif""",
        "host output peak initialization")

measurement = """  limiter_.Process(out, aux, size, model_gains_[model_]);
#ifdef TEST
  host_output_peak_out_ = 0.0f;
  host_output_peak_aux_ = 0.0f;
  for (size_t sample = 0; sample < size; ++sample) {
    float out_abs = out[sample] < 0.0f ? -out[sample] : out[sample];
    float aux_abs = aux[sample] < 0.0f ? -aux[sample] : aux[sample];
    if (out_abs > host_output_peak_out_) host_output_peak_out_ = out_abs;
    if (aux_abs > host_output_peak_aux_) host_output_peak_aux_ = aux_abs;
  }
#endif
  return true;"""
if "host_output_peak_aux_ = aux_abs" not in source:
    source = once(
        source,
        "  limiter_.Process(out, aux, size, model_gains_[model_]);\n  return true;",
        measurement,
        "post-limiter output peak measurement")

HEADER.write_text(header)
SOURCE.write_text(source)
print("Added TEST-only final OUT/AUX peak diagnostics after the owner renderer limiter.")
