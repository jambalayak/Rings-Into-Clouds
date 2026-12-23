#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add state-only sample-positioned reset events to the five Rings DSP models."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))

def once(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return text.replace(old, new, 1)

# Modal Resonator: reset only dynamic SVF histories at the event boundary.
path = DSP / "resonator.h"
s = path.read_text()
s = once(s, "    size_t sample_offset;\n    float frequency;\n  };",
          "    size_t sample_offset;\n    float frequency;\n    uint8_t reset;\n  };", "Modal reset event field")
path.write_text(s)

path = DSP / "resonator.cc"
s = path.read_text()
s = once(s, """    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset) ||
        !(events[i].frequency > 0.0f && events[i].frequency < 0.49f)) {""",
          """    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset) ||
        events[i].reset > 1u ||
        !(events[i].frequency > 0.0f && events[i].frequency < 0.49f)) {""",
          "Modal reset event validation")
s = once(s, """    if (next_event < event_count &&
        sample == events[next_event].sample_offset) {
      frequency_ = events[next_event].frequency;""",
          """    if (next_event < event_count &&
        sample == events[next_event].sample_offset) {
      if (events[next_event].reset) {
        for (int32_t mode = 0; mode < kMaxModes; ++mode) {
          f_[mode].Reset();
        }
      }
      frequency_ = events[next_event].frequency;""",
          "Modal reset at sample")
# The legacy single-event wrapper still constructs a two-field event.
# Keep the new reset marker explicitly clear for that compatibility path.
s = once(s,
          "const FrequencyEvent event = {event_offset, event_frequency};",
          "const FrequencyEvent event = {event_offset, event_frequency, 0u};",
          "Modal legacy event reset default")
path.write_text(s)

# FM Voice: reset dynamic state while preserving current patch/interpolation targets.
path = DSP / "follower.h"
s = path.read_text()
s = once(s, """  void Process(
      float sample,
      float* envelope,""",
          """  void ResetState() {
    low_mid_filter_.Reset();
    mid_high_filter_.Reset();
    std::fill(&detector_[0], &detector_[3], 0.0f);
    centroid_ = 0.0f;
  }

  void Process(
      float sample,
      float* envelope,""",
          "Follower state reset API")
path.write_text(s)

path = DSP / "fm_voice.h"
s = path.read_text()
s = once(s, "struct FMVoicePitchEvent {\n  uint16_t sample_offset;\n  float normalized_frequency;\n  uint8_t trigger;\n};",
          "struct FMVoicePitchEvent {\n  uint16_t sample_offset;\n  float normalized_frequency;\n  uint8_t trigger;\n  uint8_t reset;\n};", "FM reset event field")
s = once(s, "  void Init();\n  void Process(",
          """  void Init();
  // Clear resonator/envelope history without changing the selected patch.
  void ResetState() {
    amplitude_envelope_ = 0.0f;
    brightness_envelope_ = 0.0f;
    gain_ = 0.0f;
    fm_amount_ = 0.0f;
    carrier_phase_ = 0u;
    modulator_phase_ = 0u;
    previous_sample_ = 0.0f;
    follower_.ResetState();
  }
  void Process(""", "FM state reset API")
path.write_text(s)

path = DSP / "fm_voice.cc"
s = path.read_text()
s = once(s, """        events[i].trigger > 1u ||
        !(frequency > 0.0f && frequency <= 0.5f)) {""",
          """        events[i].trigger > 1u || events[i].reset > 1u ||
        !(frequency > 0.0f && frequency <= 0.5f)) {""",
          "FM reset event validation")
s = once(s, """    if (event_index < event_count &&
        events[event_index].sample_offset == sample) {
      if (events[event_index].trigger) TriggerInternalEnvelope();""",
          """    if (event_index < event_count &&
        events[event_index].sample_offset == sample) {
      if (events[event_index].reset) {
        ResetState();
        carrier_phase = 0u;
        modulator_phase = 0u;
        previous_sample = 0.0f;
      }
      if (events[event_index].trigger) TriggerInternalEnvelope();""",
          "FM reset at sample")
path.write_text(s)

# String: clear all delay/filter/bridge histories inside its existing full-block loop.
path = DSP / "string.h"
s = path.read_text()
s = once(s, """  void Init() {
    x_ = 0.0f;""",
          """  void ResetState() {
    x_ = 0.0f;
    x__ = 0.0f;
  }

  void Init() {
    x_ = 0.0f;""", "FIR damping history reset")
s = once(s, """  struct FrequencyEvent {
    size_t sample_offset;
    float frequency;
  };""",
          """  struct FrequencyEvent {
    size_t sample_offset;
    float frequency;
    uint8_t reset;
  };""", "String reset event field")
s = once(s, "  void Init(bool enable_dispersion);\n  void Process(",
          """  void Init(bool enable_dispersion);
  // Clear resonator history while preserving current note and patch settings.
  void ResetState();
  void Process(""", "String state reset API")
path.write_text(s)

path = DSP / "string.cc"
s = path.read_text()
s = once(s, """template<bool enable_dispersion>
void String::ProcessInternal(""",
          """void String::ResetState() {
  string_.Reset();
  stretch_.Reset();
  fir_damping_filter_.ResetState();
  iir_damping_filter_.Reset();
  dc_blocker_.Init(1.0f - 20.0f / kSampleRate);
  dispersion_noise_ = 0.0f;
  src_phase_ = 1.0f;
  out_sample_[0] = out_sample_[1] = 0.0f;
  aux_sample_[0] = aux_sample_[1] = 0.0f;
  curved_bridge_ = 0.0f;
}

template<bool enable_dispersion>
void String::ProcessInternal(""", "String state reset implementation")
s = once(s, """    if (next_event < event_count &&
        sample_index == events[next_event].sample_offset) {
      frequency_ = events[next_event].frequency;""",
          """    if (next_event < event_count &&
        sample_index == events[next_event].sample_offset) {
      if (events[next_event].reset) ResetState();
      frequency_ = events[next_event].frequency;""",
          "String reset at sample")
s = once(s, """    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset) ||
        !(events[i].frequency > 0.0f && events[i].frequency < 0.49f)) {""",
          """    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset) ||
        events[i].reset > 1u ||
        !(events[i].frequency > 0.0f && events[i].frequency < 0.49f)) {""",
          "String reset event validation")
path.write_text(s)

# Plucker: clear comb and SVF histories before the new trigger.
path = DSP / "plucker.h"
s = path.read_text()
s = once(s, """struct PluckerTriggerEvent {
  uint16_t sample_offset;
  float frequency;
  float cutoff;
  float position;
};""",
          """struct PluckerTriggerEvent {
  uint16_t sample_offset;
  float frequency;
  float cutoff;
  float position;
  uint8_t reset;
};""", "Plucker reset event field")
s = once(s, """  void Trigger(float frequency, float cutoff, float position) {""",
          """  void ResetState() {
    svf_.Reset();
    comb_filter_.Reset();
    remaining_samples_ = 0;
    comb_filter_period_ = 0.0f;
    comb_filter_gain_ = 0.0f;
  }

  void Trigger(float frequency, float cutoff, float position) {""",
          "Plucker state reset API")
s = once(s, """          !isfinite(e.position) || e.position < 0.0f ||
          e.position > 1.0f) return false;""",
          """          !isfinite(e.position) || e.position < 0.0f ||
          e.position > 1.0f || e.reset > 1u) return false;""",
          "Plucker reset event validation")
s = once(s, """        const PluckerTriggerEvent& e = events[cursor++];
        Trigger(e.frequency, e.cutoff, e.position);""",
          """        const PluckerTriggerEvent& e = events[cursor++];
        if (e.reset) ResetState();
        Trigger(e.frequency, e.cutoff, e.position);""",
          "Plucker reset at sample")
path.write_text(s)

print("Added state-preserving sample-positioned reset primitives for Modal, FM Voice, String and Plucker.");
