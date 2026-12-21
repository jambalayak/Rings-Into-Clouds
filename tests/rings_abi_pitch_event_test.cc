// SPDX-License-Identifier: GPL-3.0-only
// C ABI coverage for sample-positioned Rings String pitch events.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "rings_clouds_abi.h"

int main() {
  assert(ric_dsp_construct() == 0);
  assert(ric_dsp_init(48000u, 20000u) == 0);
  assert(ric_rings_set_polyphony(1u) == 0);

  const uint32_t models[] = {0u, 1u, 2u, 3u, 4u};
  const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
  ric_rings_performance_t state = {
      0u, 0u, 0u, 0u, 0.0f, 81.0f, 0.0f, 0};
  float input[24] = {};
  float out[24] = {};
  float aux[24] = {};
  input[0] = 0.8f;
  const ric_rings_pitch_event_t event = {12u, 0u, 93.0f};

  for (uint32_t i = 0; i < sizeof(models) / sizeof(models[0]); ++i) {
    assert(ric_rings_set_model(models[i]) == 0);
    for (uint32_t j = 0; j < 24u; ++j) out[j] = aux[j] = 0.0f;
    assert(ric_rings_process_pitch_events(
        &state, &patch, input, out, aux, 24u, &event, 1u) == 0);
    for (uint32_t j = 0; j < 24u; ++j) {
      assert(std::isfinite(out[j]));
      assert(std::isfinite(aux[j]));
    }
    for (uint32_t j = 0; j < 24u; ++j) input[j] = 0.0f;
  }

  // The public C ABI must expose the Part's active-voice pitch-event
  // support at the Eurorack Rings polyphony settings, not just mono.
  const uint32_t polyphonies[] = {2u, 4u};
  for (uint32_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
    assert(ric_rings_set_polyphony(polyphonies[p]) == 0);
    for (uint32_t i = 0; i < sizeof(models) / sizeof(models[0]); ++i) {
      assert(ric_rings_set_model(models[i]) == 0);
      for (uint32_t j = 0; j < 24u; ++j) {
        input[j] = out[j] = aux[j] = 0.0f;
      }
      input[0] = 0.8f;
      assert(ric_rings_process_pitch_events(
          &state, &patch, input, out, aux, 24u, &event, 1u) == 0);
      for (uint32_t j = 0; j < 24u; ++j) {
        assert(std::isfinite(out[j]));
        assert(std::isfinite(aux[j]));
      }
    }
  }
  // Until the DSP can route coincident pitch/strum spans across voice
  // allocation, the public ABI must reject this combination atomically at
  // polyphony 2/4 rather than silently applying it to the wrong voice.
  const ric_rings_strum_event_t poly_strum = {12u, 1u, 0u};
  for (uint32_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
    assert(ric_rings_set_polyphony(polyphonies[p]) == 0);
    for (uint32_t j = 0; j < 24u; ++j) out[j] = 0.25f, aux[j] = -0.25f;
    assert(ric_rings_process_timeline(
        &state, &patch, input, out, aux, 24u,
        &event, 1u, &poly_strum, 1u) == -1);
    for (uint32_t j = 0; j < 24u; ++j) {
      assert(out[j] == 0.25f);
      assert(aux[j] == -0.25f);
    }
  }

  assert(ric_rings_set_polyphony(1u) == 0);
  std::puts("PASS: C ABI accepts active-voice pitch events at 1/2/4 voices for all five Rings models");

  // Coincident pitch and T1 events share one timeline. The Part maps the
  // strum to the pitch active at that sample, not the block-start pitch.
  assert(ric_rings_set_model(2u) == 0);
  state.internal_exciter = 1u;
  for (uint32_t j = 0; j < 24u; ++j) input[j] = 0.0f;
  input[0] = 0.8f;
  const ric_rings_strum_event_t strum = {12u, 1u, 0u};
  for (uint32_t j = 0; j < 24u; ++j) out[j] = aux[j] = 0.0f;
  assert(ric_rings_process_timeline(
      &state, &patch, input, out, aux, 24u,
      &event, 1u, &strum, 1u) == 0);
  for (uint32_t j = 0; j < 24u; ++j) {
    assert(std::isfinite(out[j]));
    assert(std::isfinite(aux[j]));
  }

  // The ABI rejects malformed timelines before touching caller buffers.
  const ric_rings_pitch_event_t invalid[2] = {
      {15u, 0u, 90.0f}, {14u, 0u, 91.0f}};
  for (uint32_t j = 0; j < 24u; ++j) out[j] = 0.25f, aux[j] = -0.25f;
  assert(ric_rings_process_pitch_events(
      &state, &patch, input, out, aux, 24u, invalid, 2u) == -1);
  for (uint32_t j = 0; j < 24u; ++j) {
    assert(out[j] == 0.25f);
    assert(aux[j] == -0.25f);
  }

  state.strum = 1u;
  assert(ric_rings_process_pitch_events(
      &state, &patch, input, out, aux, 24u, &event, 1u) == -1);
  std::puts("PASS: C ABI pitch events for all five Rings models, combined String pitch/T1 timeline, and atomic invalid-input rejection");
  return 0;
}
