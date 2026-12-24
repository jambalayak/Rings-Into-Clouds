// SPDX-License-Identifier: GPL-3.0-only
// Exact-sample String pitch events must preserve one uninterrupted DSP history.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "rings/dsp/string.h"

namespace {
const size_t kSamples = 256;
void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}
void Init(rings::String* string) {
  string->Init(false);  // Disable dispersion noise for deterministic parity.
  string->set_frequency(220.0f / 48000.0f);
  string->set_brightness(0.72f);
  string->set_damping(0.38f);
  string->set_position(0.61f);
}
void FillInput(float* input) {
  for (size_t i = 0; i < kSamples; ++i) {
    input[i] = 0.035f * std::sin(static_cast<float>(i) * 0.173f);
  }
}
void Clear(float* out, float* aux) {
  for (size_t i = 0; i < kSamples; ++i) out[i] = aux[i] = 0.0f;
}
void TestExactSampleBoundaryAndContinuity() {
  rings::String event_string;
  rings::String reference_string;
  Init(&event_string);
  Init(&reference_string);
  float input[kSamples], event_out[kSamples], event_aux[kSamples];
  float reference_out[kSamples], reference_aux[kSamples];
  FillInput(input);
  Clear(event_out, event_aux);
  Clear(reference_out, reference_aux);

  const rings::String::FrequencyEvent events[] = {
    {440.0f / 48000.0f, 73u, 0u},
    {330.0f / 48000.0f, 171u, 0u}
  };
  Require(event_string.ProcessWithFrequencyEvents(
              input, event_out, event_aux, kSamples, events, 2),
          "valid ordered String frequency timeline was rejected");
  reference_string.Process(input, reference_out, reference_aux, kSamples);

  for (size_t i = 0; i < events[0].sample_offset; ++i) {
    Require(event_out[i] == reference_out[i] &&
                event_aux[i] == reference_aux[i],
            "String output changed before the first event sample");
  }
  double post_event_difference = 0.0;
  for (size_t i = events[0].sample_offset; i < kSamples; ++i) {
    post_event_difference += std::fabs(event_out[i] - reference_out[i]);
    post_event_difference += std::fabs(event_aux[i] - reference_aux[i]);
    Require(std::isfinite(event_out[i]) && std::isfinite(event_aux[i]),
            "String frequency event produced non-finite output");
  }
  Require(post_event_difference > 1.0e-7,
          "frequency events did not alter the String render after their offsets");

  // A following zero-input block proves that delay/filter/resampler state
  // remains live after the event-bearing full-block render.
  float silence[kSamples] = {};
  Clear(event_out, event_aux);
  Require(event_string.ProcessWithFrequencyEvents(
              silence, event_out, event_aux, kSamples, NULL, 0),
          "empty event timeline was rejected");
  double tail_energy = 0.0;
  for (size_t i = 0; i < kSamples; ++i) {
    Require(std::isfinite(event_out[i]) && std::isfinite(event_aux[i]),
            "String state became non-finite after event processing");
    tail_energy += event_out[i] * event_out[i] + event_aux[i] * event_aux[i];
  }
  Require(tail_energy > 0.0,
          "String delay/filter history was cleared by a frequency event");
}
void TestInvalidTimelineIsAtomic() {
  rings::String rejected;
  rings::String reference;
  Init(&rejected);
  Init(&reference);
  float input[kSamples], rejected_out[kSamples], rejected_aux[kSamples];
  float reference_out[kSamples], reference_aux[kSamples];
  FillInput(input);
  for (size_t i = 0; i < kSamples; ++i) {
    rejected_out[i] = 17.0f;
    rejected_aux[i] = -19.0f;
    reference_out[i] = reference_aux[i] = 0.0f;
  }
  const rings::String::FrequencyEvent invalid[] = {
    {440.0f / 48000.0f, static_cast<uint16_t>(kSamples), 0u}
  };
  Require(!rejected.ProcessWithFrequencyEvents(
              input, rejected_out, rejected_aux, kSamples, invalid, 1),
          "out-of-range String frequency event was accepted");
  for (size_t i = 0; i < kSamples; ++i) {
    Require(rejected_out[i] == 17.0f && rejected_aux[i] == -19.0f,
            "rejected event timeline modified output buffers");
  }
  Clear(rejected_out, rejected_aux);
  rejected.Process(input, rejected_out, rejected_aux, kSamples);
  reference.Process(input, reference_out, reference_aux, kSamples);
  for (size_t i = 0; i < kSamples; ++i) {
    Require(rejected_out[i] == reference_out[i] &&
                rejected_aux[i] == reference_aux[i],
            "rejected event timeline changed String DSP state");
  }
}
void TestStringInstancesRemainIndependent() {
  rings::String event_string;
  rings::String untouched_string;
  rings::String reference_string;
  Init(&event_string);
  Init(&untouched_string);
  Init(&reference_string);
  float input[kSamples], a_out[kSamples], a_aux[kSamples];
  float b_out[kSamples], b_aux[kSamples];
  float ref_out[kSamples], ref_aux[kSamples];
  FillInput(input);
  Clear(a_out, a_aux);
  Clear(b_out, b_aux);
  Clear(ref_out, ref_aux);
  const rings::String::FrequencyEvent event = {
    660.0f / 48000.0f, 91u, 0u
  };
  Require(event_string.ProcessWithFrequencyEvents(
              input, a_out, a_aux, kSamples, &event, 1),
          "independent String event was rejected");
  untouched_string.Process(input, b_out, b_aux, kSamples);
  reference_string.Process(input, ref_out, ref_aux, kSamples);
  for (size_t i = 0; i < kSamples; ++i) {
    Require(b_out[i] == ref_out[i] && b_aux[i] == ref_aux[i],
            "frequency event on one String instance changed another instance");
  }
}
}  // namespace

int main() {
  TestExactSampleBoundaryAndContinuity();
  TestInvalidTimelineIsAtomic();
  TestStringInstancesRemainIndependent();
  std::puts("PASS: String frequency events are exact-sample, atomic and lane-local");
  return 0;
}
