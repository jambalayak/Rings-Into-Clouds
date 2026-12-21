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
  const float initial = 880.0f / rings::kSampleRate;
  baseline.set_frequency(initial);
  changed.set_frequency(initial);
  baseline.set_ratio(0.43f);
  changed.set_ratio(0.43f);
  baseline.set_brightness(0.61f);
  changed.set_brightness(0.61f);
  baseline.set_damping(0.28f);
  changed.set_damping(0.28f);
  baseline.set_feedback_amount(0.72f);
  changed.set_feedback_amount(0.72f);
  baseline.set_position(0.0f);
  changed.set_position(0.0f);

  float silence[24] = {}, warm_base_out[24] = {}, warm_base_aux[24] = {};
  float warm_event_out[24] = {}, warm_event_aux[24] = {};
  assert(baseline.ProcessWithFrequencyAndTriggerEvents(
      silence, warm_base_out, warm_base_aux, 24u, NULL, 0u, NULL, 0u));
  assert(changed.ProcessWithFrequencyAndTriggerEvents(
      silence, warm_event_out, warm_event_aux, 24u, NULL, 0u, NULL, 0u));

  float input[24] = {};
  float base_out[24] = {};
  float base_aux[24] = {};
  float event_out[24] = {};
  float event_aux[24] = {};
  input[0] = 0.8f;
  const rings::FMVoiceFrequencyEvent event = {
      12u, 1760.0f / rings::kSampleRate, 1.0f};
  assert(changed.ProcessWithFrequencyAndTriggerEvents(
      input, event_out, event_aux, 24u, NULL, 0u, &event, 1u));
  assert(baseline.ProcessWithFrequencyAndTriggerEvents(
      input, base_out, base_aux, 24u, NULL, 0u, NULL, 0u));
  for (size_t i = 0; i < 12u; ++i) {
    assert(event_out[i] == base_out[i]);
    assert(event_aux[i] == base_aux[i]);
  }
  bool differs = false;
  for (size_t i = 12u; i < 24u; ++i) {
    assert(std::isfinite(event_out[i]));
    assert(std::isfinite(event_aux[i]));
    differs = differs || event_out[i] != base_out[i] ||
                          event_aux[i] != base_aux[i];
  }
  assert(differs);

  // Two-event Part-shaped timeline: a sample-zero pitch anchor followed
  // by a later target must not affect samples preceding that target.
  rings::FMVoice two_event_base;
  rings::FMVoice two_event_changed;
  two_event_base.Init();
  two_event_changed.Init();
  two_event_base.set_frequency(initial);
  two_event_changed.set_frequency(initial);
  two_event_base.set_ratio(0.43f);
  two_event_changed.set_ratio(0.43f);
  two_event_base.set_brightness(0.61f);
  two_event_changed.set_brightness(0.61f);
  two_event_base.set_damping(0.28f);
  two_event_changed.set_damping(0.28f);
  two_event_base.set_feedback_amount(0.72f);
  two_event_changed.set_feedback_amount(0.72f);
  two_event_base.set_position(0.0f);
  two_event_changed.set_position(0.0f);
  float two_base_out[24] = {}, two_base_aux[24] = {};
  float two_changed_out[24] = {}, two_changed_aux[24] = {};
  const rings::FMVoiceFrequencyEvent baseline_events[2] = {
      {0u, initial, 1.0f}, {12u, initial, 1.0f}};
  const rings::FMVoiceFrequencyEvent changed_events[2] = {
      {0u, initial, 1.0f}, {12u, 1760.0f / rings::kSampleRate, 1.0f}};
  assert(two_event_base.ProcessWithFrequencyAndTriggerEvents(
      input, two_base_out, two_base_aux, 24u, NULL, 0u,
      baseline_events, 2u));
  assert(two_event_changed.ProcessWithFrequencyAndTriggerEvents(
      input, two_changed_out, two_changed_aux, 24u, NULL, 0u,
      changed_events, 2u));
  for (size_t i = 0; i < 12u; ++i) {
    assert(two_base_out[i] == two_changed_out[i]);
    assert(two_base_aux[i] == two_changed_aux[i]);
  }
  bool two_event_differs = false;
  for (size_t i = 12u; i < 24u; ++i) {
    two_event_differs = two_event_differs ||
        two_base_out[i] != two_changed_out[i] ||
        two_base_aux[i] != two_changed_aux[i];
  }
  assert(two_event_differs);

  rings::FMVoice combined;
  combined.Init();
  combined.set_frequency(initial);
  combined.set_ratio(0.43f);
  combined.set_brightness(0.61f);
  combined.set_damping(0.28f);
  combined.set_feedback_amount(0.72f);
  combined.set_position(0.0f);
  float combined_out[24] = {};
  float combined_aux[24] = {};
  const rings::FMVoiceTriggerEvent trigger = {12u};
  assert(combined.ProcessWithFrequencyAndTriggerEvents(
      input, combined_out, combined_aux, 24u,
      &trigger, 1u, &event, 1u));
  for (size_t i = 0; i < 24u; ++i) {
    assert(std::isfinite(combined_out[i]));
    assert(std::isfinite(combined_aux[i]));
  }

  rings::FMVoice rejected;
  rejected.Init();
  rejected.set_frequency(initial);
  float reject_out[24] = {};
  float reject_aux[24] = {};
  const rings::FMVoiceFrequencyEvent invalid[2] = {
      {15u, 2000.0f / rings::kSampleRate, 1.0f},
      {14u, 1320.0f / rings::kSampleRate, 1.0f}};
  assert(!rejected.ProcessWithFrequencyAndTriggerEvents(
      input, reject_out, reject_aux, 24u, NULL, 0u, invalid, 2u));
  for (size_t i = 0; i < 24u; ++i) {
    assert(reject_out[i] == 0.0f && reject_aux[i] == 0.0f);
  }
  std::puts("PASS: FMVoice sample-positioned frequency ramp, coincident trigger, and atomic invalid-timeline rejection");
  return 0;
}
