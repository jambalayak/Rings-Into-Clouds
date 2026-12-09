#!/usr/bin/env python3
"""Apply the staged Rings strum-event API to the pinned host-test checkout.

This is a host-only source overlay. It never changes the committed upstream
submodule gitlink or the firmware build configuration.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PART_H = ROOT / "third_party/eurorack/rings/dsp/part.h"
PART_CC = ROOT / "third_party/eurorack/rings/dsp/part.cc"

header = PART_H.read_text()
implementation = PART_CC.read_text()

if "struct StrumEvent" in header or "ProcessWithStrumEvents(" in implementation:
    raise SystemExit("Rings event API overlay appears to be already applied")

namespace_anchor = "namespace rings {\n"
namespace_insert = """
// One source or a coincident T1|T2 pair at a sample position.
// This first API stage accepts offset zero only; later stages add the
// continuous block renderer required for non-zero offsets.
struct StrumEvent {
  uint16_t sample_offset;
  uint8_t source_mask;  // bit 0 = T1, bit 1 = T2
};

"""
if header.count(namespace_anchor) != 1:
    raise SystemExit("unexpected part.h namespace anchor")
header = header.replace(namespace_anchor, namespace_anchor + namespace_insert, 1)

bypass_anchor = "  inline bool bypass() const { return bypass_; }\n"
declaration = """  // Additive, legacy-equivalent event entry point. Currently accepts either
  // no events or one (possibly T1|T2) event at sample offset zero. Invalid
  // and non-zero-offset events are rejected without changing DSP state.
  bool ProcessWithStrumEvents(
      const PerformanceState& performance_state,
      const Patch& patch,
      const float* in,
      float* out,
      float* aux,
      size_t size,
      const StrumEvent* events,
      size_t event_count);

"""
if header.count(bypass_anchor) != 1:
    raise SystemExit("unexpected part.h bypass anchor")
header = header.replace(bypass_anchor, declaration + bypass_anchor, 1)

process_anchor = "void Part::Process(\n"
method = """bool Part::ProcessWithStrumEvents(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    const StrumEvent* events,
    size_t event_count) {
  // Validate the complete request before touching any DSP state.
  if (event_count > 1 || (event_count && !events)) {
    return false;
  }
  if (event_count) {
    if (events[0].sample_offset != 0 ||
        events[0].source_mask == 0 ||
        (events[0].source_mask & ~0x03u) != 0) {
      return false;
    }
  }

  if (!event_count) {
    Process(performance_state, patch, in, out, aux, size);
    return true;
  }

  // At offset zero, the existing Part implementation is the authoritative
  // reference for note-filter cadence, voice rotation and model excitation.
  // Do not emulate non-zero offsets by splitting Process() into sub-blocks.
  PerformanceState event_state = performance_state;
  event_state.strum = true;
  Process(event_state, patch, in, out, aux, size);
  return true;
}

"""
if implementation.count(process_anchor) != 1:
    raise SystemExit("unexpected part.cc Process anchor")
implementation = implementation.replace(process_anchor, method + process_anchor, 1)

# Write only after every anchor has been checked and transformed.
PART_H.write_text(header)
PART_CC.write_text(implementation)
print("Applied staged Rings ProcessWithStrumEvents host overlay.")
