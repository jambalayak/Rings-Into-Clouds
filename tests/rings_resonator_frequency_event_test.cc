// SPDX-License-Identifier: GPL-3.0-only
// Sample-positioned Modal Resonator frequency-event regression tests.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "rings/dsp/resonator.h"

namespace {
const size_t kBlock = rings::kMaxBlockSize;

void Require(bool condition, const char* message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

void Init(rings::Resonator* resonator) {
  resonator->Init();
  resonator->set_frequency(440.0f / rings::kSampleRate);
  resonator->set_structure(0.37f);
  resonator->set_brightness(0.68f);
  resonator->set_damping(0.31f);
  resonator->set_position(0.73f);
}

void RequireFinite(const float* out, const float* aux) {
  for (size_t i = 0; i < kBlock; ++i) {
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "frequency event produced non-finite output");
  }
}

void CheckSingleEvent(size_t offset) {
  rings::Resonator event_resonator;
  rings::Resonator reference_resonator;
  Init(&event_resonator);
  Init(&reference_resonator);

  float input[kBlock] = {};
  float event_out[kBlock] = {}, event_aux[kBlock] = {};
  float reference_out[kBlock] = {}, reference_aux[kBlock] = {};
  for (size_t i = 0; i < kBlock; ++i) {
    input[i] = 0.2f * std::sin(static_cast<float>(i) * 0.17f);
  }

  const rings::Resonator::FrequencyEvent event = {
      offset, 660.0f / rings::kSampleRate};
  Require(event_resonator.ProcessWithFrequencyEvents(
              input, event_out, event_aux, kBlock, &event, 1),
          "valid single frequency event was rejected");
  reference_resonator.Process(input, reference_out, reference_aux, kBlock);
  RequireFinite(event_out, event_aux);

  for (size_t i = 0; i < offset; ++i) {
    Require(event_out[i] == reference_out[i] &&
            event_aux[i] == reference_aux[i],
            "frequency event changed samples before its offset");
  }
  if (offset + 1 < kBlock) {
    bool changed = false;
    for (size_t i = offset; i < kBlock; ++i) {
      changed = changed || event_out[i] != reference_out[i] ||
                event_aux[i] != reference_aux[i];
    }
    Require(changed, "frequency event had no effect at or after its offset");
  } else {
    // A final-sample event has no later output in this block. Its frequency
    // must nevertheless become the next block's starting DSP state.
    float next_event_out[kBlock] = {}, next_event_aux[kBlock] = {};
    float next_reference_out[kBlock] = {}, next_reference_aux[kBlock] = {};
    event_resonator.Process(input, next_event_out, next_event_aux, kBlock);
    reference_resonator.Process(input, next_reference_out,
                                next_reference_aux, kBlock);
    // A control resonator receives the same frequency before the next
    // block. The event path must arrive at exactly that persistent state.
    reference_resonator.set_frequency(660.0f / rings::kSampleRate);
    reference_resonator.Process(input, next_reference_out,
                                next_reference_aux, kBlock);
    for (size_t i = 0; i < kBlock; ++i) {
      Require(next_event_out[i] == next_reference_out[i] &&
              next_event_aux[i] == next_reference_aux[i],
              "final-sample event did not match next-block target-frequency state");
    }
  }
}

void CheckOffsetZeroMatchesPresetFrequency() {
  rings::Resonator event_resonator;
  rings::Resonator preset_resonator;
  Init(&event_resonator);
  Init(&preset_resonator);
  preset_resonator.set_frequency(660.0f / rings::kSampleRate);

  float input[kBlock] = {};
  float event_out[kBlock] = {}, event_aux[kBlock] = {};
  float preset_out[kBlock] = {}, preset_aux[kBlock] = {};
  for (size_t i = 0; i < kBlock; ++i) {
    input[i] = 0.16f * std::sin(static_cast<float>(i) * 0.13f);
  }

  const rings::Resonator::FrequencyEvent event = {
      0, 660.0f / rings::kSampleRate};
  Require(event_resonator.ProcessWithFrequencyEvents(
              input, event_out, event_aux, kBlock, &event, 1),
          "offset-zero frequency event was rejected");
  preset_resonator.Process(input, preset_out, preset_aux, kBlock);
  for (size_t i = 0; i < kBlock; ++i) {
    Require(event_out[i] == preset_out[i] &&
            event_aux[i] == preset_aux[i],
            "offset-zero event differs from block-entry target frequency");
  }
}

void CheckMultipleEvents() {
  rings::Resonator two_event_resonator;
  rings::Resonator one_event_resonator;
  Init(&two_event_resonator);
  Init(&one_event_resonator);
  float input[kBlock] = {};
  float two_out[kBlock] = {}, two_aux[kBlock] = {};
  float one_out[kBlock] = {}, one_aux[kBlock] = {};
  for (size_t i = 0; i < kBlock; ++i) {
    input[i] = 0.18f * std::cos(static_cast<float>(i) * 0.11f);
  }

  const size_t second_offset = kBlock - 5;
  const rings::Resonator::FrequencyEvent events[2] = {
      {3, 523.25f / rings::kSampleRate},
      {second_offset, 783.99f / rings::kSampleRate}};
  const rings::Resonator::FrequencyEvent first = events[0];
  Require(two_event_resonator.ProcessWithFrequencyEvents(
              input, two_out, two_aux, kBlock, events, 2),
          "valid ordered frequency events were rejected");
  Require(one_event_resonator.ProcessWithFrequencyEvents(
              input, one_out, one_aux, kBlock, &first, 1),
          "single-event reference was rejected");
  RequireFinite(two_out, two_aux);

  for (size_t i = 0; i < second_offset; ++i) {
    Require(two_out[i] == one_out[i] && two_aux[i] == one_aux[i],
            "second frequency event changed earlier samples");
  }
  bool changed = false;
  for (size_t i = second_offset; i < kBlock; ++i) {
    changed = changed || two_out[i] != one_out[i] ||
              two_aux[i] != one_aux[i];
  }
  Require(changed, "second frequency event had no post-offset effect");
}

void CheckInvalidTimelineIsAtomic() {
  rings::Resonator rejected;
  rings::Resonator untouched;
  Init(&rejected);
  Init(&untouched);
  float input[kBlock] = {};
  float rejected_out[kBlock] = {}, rejected_aux[kBlock] = {};
  float untouched_out[kBlock] = {}, untouched_aux[kBlock] = {};
  for (size_t i = 0; i < kBlock; ++i) input[i] = 0.1f;

  const rings::Resonator::FrequencyEvent invalid[2] = {
      {7, 600.0f / rings::kSampleRate},
      {7, 700.0f / rings::kSampleRate}};
  Require(!rejected.ProcessWithFrequencyEvents(
              input, rejected_out, rejected_aux, kBlock, invalid, 2),
          "duplicate sample offsets were accepted");
  Require(!rejected.ProcessWithFrequencyEvent(
              input, rejected_out, rejected_aux, kBlock, kBlock,
              500.0f / rings::kSampleRate),
          "out-of-block frequency event was accepted");

  rejected.Process(input, rejected_out, rejected_aux, kBlock);
  untouched.Process(input, untouched_out, untouched_aux, kBlock);
  for (size_t i = 0; i < kBlock; ++i) {
    Require(rejected_out[i] == untouched_out[i] &&
            rejected_aux[i] == untouched_aux[i],
            "rejected timeline mutated resonator or output state");
  }
}
}  // namespace

int main() {
  CheckSingleEvent(0);
  CheckSingleEvent(1);
  CheckSingleEvent(17);
  CheckSingleEvent(kBlock - 1);
  CheckOffsetZeroMatchesPresetFrequency();
  CheckMultipleEvents();
  CheckInvalidTimelineIsAtomic();
  std::puts("Modal Resonator sample-positioned frequency-event tests: PASS");
  return 0;
}
