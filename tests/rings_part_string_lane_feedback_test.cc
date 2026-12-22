// SPDX-License-Identifier: GPL-3.0-only
// Verifies persistent sympathetic feedback is isolated across every supported
// Rings polyphony setting (1-4), for both sympathetic-string models.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"

namespace {
const size_t kSamples = rings::kMaxBlockSize;
class Fixture {
 public:
  Fixture() {
    std::memset(storage_, 0, sizeof(storage_));
    part_ = new (storage_) rings::Part();
    part_->Init(reverb_buffer_);
  }
  ~Fixture() { part_->~Part(); }
  rings::Part* get() { return part_; }
 private:
  uint16_t reverb_buffer_[32768] = {};
  alignas(rings::Part) unsigned char storage_[sizeof(rings::Part)];
  rings::Part* part_;
};
void Require(bool ok, const char* message) {
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
void TestLaneFeedbackIsIndependent(
    rings::ResonatorModel model, int polyphony) {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(model);
  part->set_polyphony(polyphony);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = false;
  state.note = 48.0f;
  state.strum = false;
  float input[kSamples], out[kSamples], aux[kSamples];
  float feedback[rings::kMaxPolyphony][kSamples] = {};
  float energy[rings::kMaxPolyphony] = {};
  for (size_t sample = 0; sample < kSamples; ++sample)
    input[sample] = 0.08f * std::sin(static_cast<float>(sample) * 0.137f);

  // The first block addresses lane zero. Subsequent strums use the upstream
  // round-robin order, including its distinct three-lane ping pattern.
  part->Process(state, patch, input, out, aux, kSamples);
  part->HostCopySympatheticFeedback(0, feedback[0], kSamples);
  const int lane_order[4] = {1, 2, 3, 0};
  const int lane_order_3[3] = {1, 0, 2};
  const int steps = polyphony == 3 ? 3 : polyphony - 1;\n  for (int step = 1; step <= steps; ++step) {
    const int lane = polyphony == 3 ? lane_order_3[step - 1]
                                    : lane_order[step - 1];
    state.note = 48.0f + 5.0f * static_cast<float>(step);
    state.strum = true;
    const float phase = 0.41f * static_cast<float>(step);
    const float rate = 0.091f + 0.013f * static_cast<float>(step);
    for (size_t sample = 0; sample < kSamples; ++sample)
      input[sample] = (0.045f + 0.009f * step) *
          std::sin(static_cast<float>(sample) * rate + phase);
    part->Process(state, patch, input, out, aux, kSamples);
    part->HostCopySympatheticFeedback(lane, feedback[lane], kSamples);
  }

  for (int lane = 0; lane < polyphony; ++lane) {
    for (size_t sample = 0; sample < kSamples; ++sample)
      energy[lane] += feedback[lane][sample] * feedback[lane][sample];
    Require(energy[lane] > 1.0e-12f,
            "every addressed lane should retain its own feedback state");
    for (int other = 0; other < lane; ++other) {
      float difference = 0.0f;
      for (size_t sample = 0; sample < kSamples; ++sample)
        difference += std::fabs(
            feedback[lane][sample] - feedback[other][sample]);
      Require(difference > 1.0e-6f,
              "simultaneously live lane feedback buffers must not alias");
    }
  }
}
}
int main() {
  for (int polyphony = 1; polyphony <= rings::kMaxPolyphony; ++polyphony) {
    TestLaneFeedbackIsIndependent(
        rings::RESONATOR_MODEL_SYMPATHETIC_STRING, polyphony);
    TestLaneFeedbackIsIndependent(
        rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED, polyphony);
  }
  std::puts("PASS: sympathetic feedback remains lane-local at polyphony 1-4");
  return 0;
}
