// SPDX-License-Identifier: GPL-3.0-only
// Sample-positioned state reset primitives for all retained Rings models.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "rings/dsp/resonator.h"
#include "rings/dsp/fm_voice.h"
#include "rings/dsp/string.h"
#include "rings/dsp/plucker.h"
#include "stmlib/utils/random.h"

namespace {
const size_t N = 64;
void Require(bool ok, const char* why) {
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", why); std::exit(1); }
}
void Compare(const float* a, const float* b, size_t begin, size_t end,
             const char* why) {
  for (size_t i = begin; i < end; ++i) {
    if (!std::isfinite(a[i]) || !std::isfinite(b[i]) ||
        std::fabs(a[i] - b[i]) > 1.0e-7f) {
      std::fprintf(stderr, "FAIL: %s at sample %lu: %.9g != %.9g\n",
          why, static_cast<unsigned long>(i), a[i], b[i]);
      std::exit(1);
    }
  }
}
void Fill(float* in) {
  for (size_t i = 0; i < N; ++i)
    in[i] = 0.13f * std::sin(static_cast<float>(i) * 0.173f);
}
void RequirePostDifference(const float* a, const float* b, size_t offset,
                           const char* why) {
  bool changed = false;
  for (size_t i = offset; i < N; ++i)
    changed = changed || std::fabs(a[i] - b[i]) > 1.0e-8f;
  Require(changed, why);
}

void TestModalReset() {
  rings::Resonator reset, control;
  reset.Init(); control.Init();
  reset.set_frequency(0.012f); control.set_frequency(0.012f);
  reset.set_structure(0.37f); control.set_structure(0.37f);
  reset.set_brightness(0.68f); control.set_brightness(0.68f);
  reset.set_damping(0.31f); control.set_damping(0.31f);
  reset.set_position(0.73f); control.set_position(0.73f);
  float in[N], a[N], aa[N], b[N], ba[N];
  Fill(in);
  reset.Process(in, a, aa, N);
  control.Process(in, b, ba, N);
  const size_t offset = 19;
  rings::Resonator::FrequencyEvent event = {0.021f, static_cast<uint16_t>(offset), 1u};
  rings::Resonator::FrequencyEvent no_reset = {0.021f, static_cast<uint16_t>(offset), 0u};
  Require(reset.ProcessWithFrequencyEvents(in, a, aa, N, &event, 1),
          "Modal reset event rejected");
  Require(control.ProcessWithFrequencyEvents(in, b, ba, N, &no_reset, 1),
          "Modal frequency-only control event rejected");
  Compare(a, b, 0, offset, "Modal reset changed pre-event main output");
  Compare(aa, ba, 0, offset, "Modal reset changed pre-event aux output");
  RequirePostDifference(b, a, offset, "Modal reset did not clear old modal history");
}

void TestFMVoiceReset() {
  rings::FMVoice reset, control;
  reset.Init(); control.Init();
  reset.set_frequency(0.012f); control.set_frequency(0.012f);
  reset.set_ratio(0.63f); control.set_ratio(0.63f);
  reset.set_brightness(0.68f); control.set_brightness(0.68f);
  reset.set_damping(0.31f); control.set_damping(0.31f);
  reset.set_feedback_amount(0.37f); control.set_feedback_amount(0.37f);
  float in[N], a[N], aa[N], b[N], ba[N];
  Fill(in);
  reset.Process(in, a, aa, N);
  control.Process(in, b, ba, N);
  const size_t offset = 19;
  rings::FMVoicePitchEvent event = {0.021f, static_cast<uint16_t>(offset), 0u, 1u};
  rings::FMVoicePitchEvent no_reset = {0.021f, static_cast<uint16_t>(offset), 0u, 0u};
  Require(reset.ProcessWithPitchEvents(in, a, aa, N, &event, 1),
          "FM Voice reset event rejected");
  Require(control.ProcessWithPitchEvents(in, b, ba, N, &no_reset, 1),
          "FM Voice pitch-only control event rejected");
  Compare(a, b, 0, offset, "FM reset changed pre-event main output");
  Compare(aa, ba, 0, offset, "FM reset changed pre-event aux output");
  RequirePostDifference(b, a, offset, "FM reset did not clear old oscillator/envelope history");
}

void TestStringReset() {
  rings::String reset, control;
  reset.Init(true); control.Init(true);
  reset.set_frequency(0.012f); control.set_frequency(0.012f);
  reset.set_dispersion(0.37f); control.set_dispersion(0.37f);
  reset.set_brightness(0.68f); control.set_brightness(0.68f);
  reset.set_damping(0.31f); control.set_damping(0.31f);
  reset.set_position(0.73f); control.set_position(0.73f);
  float in[N], a[N] = {}, aa[N] = {}, b[N] = {}, ba[N] = {};
  Fill(in);
  stmlib::Random::Seed(0x12345678u); reset.Process(in, a, aa, N);
  stmlib::Random::Seed(0x12345678u); control.Process(in, b, ba, N);
  Fill(in);
  const size_t offset = 19;
  rings::String::FrequencyEvent event = {0.021f, static_cast<uint16_t>(offset), 1u};
  rings::String::FrequencyEvent no_reset = {0.021f, static_cast<uint16_t>(offset), 0u};
  stmlib::Random::Seed(0x87654321u);
  Require(reset.ProcessWithFrequencyEvents(in, a, aa, N, &event, 1),
          "String reset event rejected");
  stmlib::Random::Seed(0x87654321u);
  Require(control.ProcessWithFrequencyEvents(in, b, ba, N, &no_reset, 1),
          "String frequency-only control event rejected");
  Compare(a, b, 0, offset, "String reset changed pre-event main output");
  Compare(aa, ba, 0, offset, "String reset changed pre-event aux output");
  RequirePostDifference(b, a, offset, "String reset did not clear delay/bridge history");
}

void TestPluckerReset() {
  rings::Plucker reset, control;
  reset.Init(); control.Init();
  float a[N] = {}, b[N] = {};
  stmlib::Random::Seed(0x12345678u);
  reset.Trigger(0.02f, 0.12f, 0.35f);
  reset.Process(a, N);
  stmlib::Random::Seed(0x12345678u);
  control.Trigger(0.02f, 0.12f, 0.35f);
  control.Process(b, N);
  const size_t offset = 19;
  rings::PluckerTriggerEvent event = {
      0.014f, static_cast<uint16_t>(offset), 1u};
  rings::PluckerTriggerEvent no_reset = {
      0.014f, static_cast<uint16_t>(offset), 0u};
  const float cutoff_ratio = 0.27f / (0.014f * 8.0f);
  stmlib::Random::Seed(0x87654321u);
  Require(reset.ProcessWithTriggerEvents(a, N, &event, 1, cutoff_ratio, 0.58f),
          "Plucker reset event rejected");
  stmlib::Random::Seed(0x87654321u);
  Require(control.ProcessWithTriggerEvents(b, N, &no_reset, 1, cutoff_ratio, 0.58f),
          "Plucker trigger-only control event rejected");
  Compare(a, b, 0, offset, "Plucker reset changed pre-event output");
  RequirePostDifference(b, a, offset, "Plucker reset did not clear comb/SVF history");
}
}
int main() {
  TestModalReset();
  TestFMVoiceReset();
  TestStringReset();
  TestPluckerReset();
  std::puts("Rings sample-positioned DSP reset primitive tests: PASS");
  return 0;
}
