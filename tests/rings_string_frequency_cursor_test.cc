// SPDX-License-Identifier: GPL-3.0-only
// Direct host coverage for the product-owned String frequency cursor.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "rings/dsp/string.h"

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
