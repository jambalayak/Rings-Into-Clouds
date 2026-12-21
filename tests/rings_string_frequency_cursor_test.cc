// SPDX-License-Identifier: GPL-3.0-only
// Direct host coverage for the product-owned String frequency cursor.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "rings/dsp/string.h"
#include "stmlib/utils/random.h"

int main() {
  rings::String baseline;
  rings::String changed;
  baseline.Init(false);
  changed.Init(false);
  const float initial = 1000.0f / rings::kSampleRate;
  baseline.set_frequency(initial);
  changed.set_frequency(initial);
  baseline.set_dispersion(0.0f);
  changed.set_dispersion(0.0f);
  baseline.set_brightness(0.58f);
  changed.set_brightness(0.58f);
  baseline.set_damping(0.31f);
  changed.set_damping(0.31f);
  baseline.set_position(0.73f);
  changed.set_position(0.73f);

  float input[64] = {};
  float base_out[64] = {};
  float base_aux[64] = {};
  float event_out[64] = {};
  float event_aux[64] = {};
  input[0] = 0.7f;
  const rings::String::FrequencyEvent event = {
      24u, 2000.0f / rings::kSampleRate, 1.0f};
  assert(changed.ProcessWithFrequencyEvents(
      input, event_out, event_aux, 64u, &event, 1u));
  baseline.Process(input, base_out, base_aux, 64u);

  for (size_t i = 0; i < 24u; ++i) {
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

  // Multiple events with dispersion enabled must not let the later
  // pitch change alter samples before its own offset.
  rings::String dispersed_baseline;
  rings::String dispersed_changed;
  dispersed_baseline.Init(true);
  dispersed_changed.Init(true);
  const float part_initial = 880.0f / rings::kSampleRate;
  const float part_target = 1760.0f / rings::kSampleRate;
  const float part_dispersion = (0.43f - 0.26f) * 1.35135f;
  rings::String* dispersed_strings[2] = {
      &dispersed_baseline, &dispersed_changed};
  for (size_t i = 0; i < 2u; ++i) {
    rings::String* string = dispersed_strings[i];
    string->set_frequency(part_initial);
    string->set_dispersion(part_dispersion);
    string->set_brightness(0.61f);
    string->set_damping(0.28f);
    string->set_position(0.72f);
  }
  float dispersed_base_out[64] = {}, dispersed_base_aux[64] = {};
  float dispersed_event_out[64] = {}, dispersed_event_aux[64] = {};
  const rings::String::FrequencyEvent start_event = {
      0u, part_initial, 1.0f};
  const rings::String::FrequencyEvent multiple_events[2] = {
      {0u, part_initial, 1.0f}, {12u, part_target, 1.0f}};
  stmlib::Random::Seed(0x52494331u);
  assert(dispersed_baseline.ProcessWithFrequencyEvents(
      input, dispersed_base_out, dispersed_base_aux, 64u,
      &start_event, 1u));
  stmlib::Random::Seed(0x52494331u);
  assert(dispersed_changed.ProcessWithFrequencyEvents(
      input, dispersed_event_out, dispersed_event_aux, 64u,
      multiple_events, 2u));
  for (size_t i = 0; i < 12u; ++i) {
    assert(dispersed_event_out[i] == dispersed_base_out[i]);
    assert(dispersed_event_aux[i] == dispersed_base_aux[i]);
  }
  bool multiple_event_differs = false;
  for (size_t i = 12u; i < 64u; ++i) {
    multiple_event_differs = multiple_event_differs ||
        dispersed_event_out[i] != dispersed_base_out[i] ||
        dispersed_event_aux[i] != dispersed_base_aux[i];
  }
  assert(multiple_event_differs);

  // Invalid order is rejected before output or DSP state is touched.
  rings::String rejected;
  rejected.Init(false);
  rejected.set_frequency(initial);
  float reject_out[64] = {};
  float reject_aux[64] = {};
  const rings::String::FrequencyEvent invalid[2] = {
      {30u, 2000.0f / rings::kSampleRate, 1.0f},
      {29u, 330.0f / rings::kSampleRate, 1.0f}};
  assert(!rejected.ProcessWithFrequencyEvents(
      input, reject_out, reject_aux, 64u, invalid, 2u));
  for (size_t i = 0; i < 64u; ++i) {
    assert(reject_out[i] == 0.0f && reject_aux[i] == 0.0f);
  }
  std::puts("PASS: String frequency cursor exact pre-event continuity, audible post-event change, and atomic invalid-timeline rejection");
  return 0;
}
