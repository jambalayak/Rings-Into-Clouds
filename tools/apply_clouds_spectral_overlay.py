#!/usr/bin/env python3
"""Apply the product-owned Spectral workspace overlay to pinned Clouds sources.

Spectral uses the phase-vocoder buffers only. The other Clouds modes retain
their normal diffuser, reverb, correlator and pitch-shifter workspace.
"""
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DSP = Path(os.environ.get(
    "CLOUDS_DSP_ROOT", ROOT / "third_party/eurorack/clouds/dsp"
)).resolve()
HEADER = DSP / "granular_processor.h"
SOURCE = DSP / "granular_processor.cc"


def replace_once(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit(f"unexpected {label} anchor count: {count}")
    return text.replace(old, new, 1)


header = HEADER.read_text()
source = SOURCE.read_text()

method = """  // Repoint the two caller-owned buffers before Prepare(). This is used
  // only for the mutually-exclusive Spectral workspace layout.
  void SetBufferLayout(void* buffer0, size_t size0,
                       void* buffer1, size_t size1) {
    buffer_[0] = buffer0;
    buffer_[1] = buffer1;
    buffer_size_[0] = size0;
    buffer_size_[1] = size1;
  }

"""
if "void SetBufferLayout(" not in header:
    header = replace_once(
        header, "  void Prepare();\n",
        method + "  void Prepare();\n", "public buffer-layout API"
    )

workspace_old = """    BufferAllocator allocator(workspace, workspace_size);
    diffuser_.Init(allocator.Allocate<float>(2048));
    reverb_.Init(allocator.Allocate<uint16_t>(16384));
    
    size_t correlator_block_size = (kMaxWSOLASize / 32) + 2;
    uint32_t* correlator_data = allocator.Allocate<uint32_t>(
        correlator_block_size * 3);
    correlator_.Init(
        &correlator_data[0],
        &correlator_data[correlator_block_size]);
    pitch_shifter_.Init((uint16_t*)correlator_data);
"""
workspace_new = """    if (playback_mode_ != PLAYBACK_MODE_SPECTRAL) {
      BufferAllocator allocator(workspace, workspace_size);
      diffuser_.Init(allocator.Allocate<float>(2048));
      reverb_.Init(allocator.Allocate<uint16_t>(16384));

      size_t correlator_block_size = (kMaxWSOLASize / 32) + 2;
      uint32_t* correlator_data = allocator.Allocate<uint32_t>(
          correlator_block_size * 3);
      correlator_.Init(
          &correlator_data[0],
          &correlator_data[correlator_block_size]);
      pitch_shifter_.Init((uint16_t*)correlator_data);
    }
"""
if "Spectral uses no shared FX workspace" not in source:
    source = replace_once(source, workspace_old, workspace_new,
                          "Spectral FX workspace allocation")
    source = source.replace(
        "    if (playback_mode_ != PLAYBACK_MODE_SPECTRAL) {\n      BufferAllocator allocator",
        "    // Spectral owns both external buffers; its processing path does not\n"
        "    // use the shared FX/correlator workspace.\n"
        "    if (playback_mode_ != PLAYBACK_MODE_SPECTRAL) {\n"
        "      BufferAllocator allocator", 1
    )
    source = source.replace(
        "void GranularProcessor::Prepare() {",
        "// Spectral uses no shared FX workspace; its two channel buffers are\n"
        "// dedicated to the phase vocoder.\n"
        "void GranularProcessor::Prepare() {", 1
    )

reverb_call = "  reverb_.Process(out_, size);"
if "Spectral bypasses the unused internal reverb" not in source:
    source = replace_once(
        source, reverb_call,
        "  // Spectral has no Clouds FX workspace; the product master reverb is\n"
        "  // the retained reverb stage for this mode.\n"
        "  if (playback_mode_ != PLAYBACK_MODE_SPECTRAL) {\n"
        "    reverb_.Process(out_, size);\n"
        "  }",
        "Spectral internal reverb bypass"
    )

HEADER.write_text(header)
SOURCE.write_text(source)
print("PASS: applied product Clouds Spectral workspace overlay")
