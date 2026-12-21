// SPDX-License-Identifier: GPL-3.0-only
// Direct FMVoice frequency cursor and coincident trigger coverage.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "rings/dsp/fm_voice.h"

int main() {
  rings::FMVoice baseline;
  rings::FMVoice changed;
  baseline.Init();
  changed.Init();
  const float initial = 1000.0f / rings::kSampleRate;
  baseline.set_frequency(initial);
  changed.set_frequency(initial);
  baseline.set_ratio(0.43f);
  changed.set_ratio(0.43f);
  baseline.set_brightness(0.62f);
  changed.set_brightness(0.62f);
  baseline.set_damping(0.31f);
  changed.set_damping(0.31f);
  baseline.set_feedback_amount(0.5f);
  changed.set_feedback_amount(0.5f);

  float input[64] = {};
  float base_out[64] = {};
  float base_aux[64] = {};
  float event_out[64] = {};
  float event_aux[64] = {};
  for (size_t i = 0; i < 64u; ++i) input[i] = 0.8f;
  const rings::FMVoiceFrequencyEvent event = {
      12u, 2000.0f / rings::kSampleRate, 1.0f};
  assert(changed.ProcessWithFrequencyAndTriggerEvents(
      input, event_out, event_aux, 64u, NULL, 0u, &event, 1u));
  baseline.Process(input, base_out, base_aux, 64u);
  for (size_t i = 0; i < 12u; ++i) {
    assert(event_out[i] == base_out[i]);
    assert(event_aux[i] == base_aux[i]);
  }
  bool differs = false;
  for (size_t i = 24u; i < 64u; ++i) {
    assert(std::isfinite(event_out[i]));
    assert(std::isfinite(event_aux[i]));
    differs = differs || event_out[i] != base_out[i] ||
                          event_aux[i] != base_aux[i];
  }
  assert(differs);

  rings::FMVoice combined;
  combined.Init();
  combined.set_frequency(initial);
  combined.set_ratio(0.43f);
  combined.set_brightness(0.62f);
  combined.set_damping(0.31f);
  combined.set_feedback_amount(0.5f);
  float combined_out[64] = {};
  float combined_aux[64] = {};
  const rings::FMVoiceTriggerEvent trigger = {12u};
  assert(combined.ProcessWithFrequencyAndTriggerEvents(
      input, combined_out, combined_aux, 64u,
      &trigger, 1u, &event, 1u));
  for (size_t i = 0; i < 64u; ++i) {
    assert(std::isfinite(combined_out[i]));
    assert(std::isfinite(combined_aux[i]));
  }

  rings::FMVoice rejected;
  rejected.Init();
  rejected.set_frequency(initial);
  float reject_out[64] = {};
  float reject_aux[64] = {};
  const rings::FMVoiceFrequencyEvent invalid[2] = {
      {30u, 2000.0f / rings::kSampleRate, 1.0f},
      {29u, 1500.0f / rings::kSampleRate, 1.0f}};
  assert(!rejected.ProcessWithFrequencyAndTriggerEvents(
      input, reject_out, reject_aux, 64u, NULL, 0u, invalid, 2u));
  for (size_t i = 0; i < 64u; ++i) {
    assert(reject_out[i] == 0.0f && reject_aux[i] == 0.0f);
  }
  std::puts("PASS: FMVoice sample-positioned frequency ramp, coincident trigger, and atomic invalid-timeline rejection");
  return 0;
}
