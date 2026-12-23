#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add a lane-local Rings Part reset primitive to the generated pinned DSP tree."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get(
    "RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
PART_H = RINGS_DSP / "part.h"
PART_CC = RINGS_DSP / "part.cc"
header = PART_H.read_text()
source = PART_CC.read_text()

declared = "bool ResetVoice(int32_t voice);" in header
implemented = "bool Part::ResetVoice(int32_t voice)" in source
if declared and implemented:
    print("Part::ResetVoice already present in generated source")
    raise SystemExit(0)
if declared != implemented:
    raise SystemExit("Part::ResetVoice declaration/implementation mismatch")

anchor = "  inline bool bypass() const { return bypass_; }"
if header.count(anchor) != 1:
    raise SystemExit("unexpected Part public API insertion anchor")
header = header.replace(
    anchor,
    """  // Reset exactly one stolen lane before assigning its next owner. Other
  // lanes, their resonator tails, the shared limiter and note filter survive.
  bool ResetVoice(int32_t voice);
""" + anchor, 1)

definition = """bool Part::ResetVoice(int32_t voice) {
  // Validate before touching any DSP state.
  if (voice < 0 || voice >= polyphony_ || voice >= kMaxPolyphony) {
    return false;
  }

  // Reject unsupported/retired model IDs before resetting even the common
  // lane state. A failed reset must be a no-op for every DSP model.
  switch (model_) {
    case RESONATOR_MODEL_MODAL:
    case RESONATOR_MODEL_SYMPATHETIC_STRING:
    case RESONATOR_MODEL_STRING:
    case RESONATOR_MODEL_FM_VOICE:
    case RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED:
      break;
    default:
      return false;
  }

  excitation_filter_[voice].Init();
  dc_blocker_[voice].Init(1.0f - 10.0f / kSampleRate);
  plucker_[voice].Init();

  switch (model_) {
    case RESONATOR_MODEL_MODAL: {
      resonator_[voice].Init();
      resonator_[voice].set_resolution(64 / polyphony_ - 4);
      break;
    }
    case RESONATOR_MODEL_FM_VOICE: {
      fm_voice_[voice].Init();
      break;
    }
    case RESONATOR_MODEL_SYMPATHETIC_STRING:
    case RESONATOR_MODEL_STRING:
    case RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED: {
      static const float lfo_frequencies[kNumStrings] = {
        0.5f, 0.4f, 0.35f, 0.23f, 0.211f, 0.2f, 0.171f
      };
      const int32_t num_strings = model_ == RESONATOR_MODEL_STRING
          ? 1 : 2 * kMaxPolyphony / polyphony_;
      const bool has_dispersion = model_ == RESONATOR_MODEL_STRING;
      for (int32_t string = 0; string < num_strings; ++string) {
        const int32_t index = voice + string * polyphony_;
        string_[index].Init(has_dispersion);
        const float f_lfo = float(kMaxBlockSize) / float(kSampleRate) *
            lfo_frequencies[index];
        lfo_[index].Init<COSINE_OSCILLATOR_APPROXIMATE>(f_lfo);
      }
      fill(&sympathetic_resonator_input_[voice][0],
           &sympathetic_resonator_input_[voice][kMaxBlockSize], 0.0f);
      break;
    }
    default:
      return false;
  }
  return true;
}

"""
if "bool Part::ResetVoice(int32_t voice)" in source:
    raise SystemExit("Part::ResetVoice implementation already exists")
anchor = "void Part::ConfigureResonators() {"
if source.count(anchor) != 1:
    raise SystemExit("unexpected Part::ConfigureResonators insertion anchor")
source = source.replace(anchor, definition + anchor, 1)

PART_H.write_text(header)
PART_CC.write_text(source)
print("Added lane-local reset for Modal, both sympathetic String models, Inharmonic String, and FM Voice.")
