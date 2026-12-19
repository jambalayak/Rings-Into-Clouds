#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add mapping probes only to the isolated generated Rings host-test copy."""
import os
from pathlib import Path

root = Path(os.environ["RINGS_HOST_ROOT"])
part_cc = root / "rings/dsp/part.cc"
source = part_cc.read_text()

anchor = '#include "rings/dsp/part.h"'
instrumentation = anchor + """
#ifdef TEST
static uint16_t rings_host_string_render_mask[4] = {};
static float rings_host_string_render_frequency[8] = {};
extern "C" uint16_t RingsHostStringRenderMask(int voice) {
  return rings_host_string_render_mask[voice];
}
extern "C" float RingsHostStringRenderFrequency(int slot) {
  return rings_host_string_render_frequency[slot];
}
#endif
"""
if "RingsHostStringRenderMask" not in source:
    if source.count(anchor) != 1:
        raise SystemExit("unexpected Part include anchor")
    source = source.replace(anchor, instrumentation, 1)

anchor = "  ConfigureResonators();"
replacement = """#ifdef TEST
  for (int32_t voice = 0; voice < kMaxPolyphony; ++voice) {
    rings_host_string_render_mask[voice] = 0;
  }
  for (int32_t slot = 0; slot < kNumStrings; ++slot) {
    rings_host_string_render_frequency[slot] = 0.0f;
  }
#endif
  ConfigureResonators();"""
if "rings_host_string_render_mask[voice] = 0" not in source:
    if source.count(anchor) != 1:
        raise SystemExit("unexpected ConfigureResonators anchor")
    source = source.replace(anchor, replacement, 1)

anchor = "    int32_t i = voice + string * polyphony_;"
replacement = anchor + """
#ifdef TEST
    rings_host_string_render_mask[voice] |= static_cast<uint16_t>(1u << i);
    rings_host_string_render_frequency[i] = frequencies[string];
#endif
"""
if "rings_host_string_render_frequency[i]" not in source:
    if source.count(anchor) != 1:
        raise SystemExit("unexpected String slot mapping anchor")
    source = source.replace(anchor, replacement, 1)

part_cc.write_text(source)
print("Added TEST-only per-voice String slot masks and per-slot frequency snapshots.")
