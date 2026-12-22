// SPDX-License-Identifier: GPL-3.0-only
// Verifies persistent sympathetic feedback is isolated per Rings lane.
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
void TestLaneFeedbackIsIndependent(rings::ResonatorModel model) {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(model);
  part->set_polyphony(4);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = false;
  state.note = 60.0f;
  state.strum = false;
  float input[kSamples], out[kSamples], aux[kSamples];
  float lane0[kSamples], lane1[kSamples];
  for (size_t i = 0; i < kSamples; ++i)
    input[i] = 0.08f * std::sin(static_cast<float>(i) * 0.17f);
  // Excite lane 0, then advance the stock round-robin allocator and excite
  // lane 1. Both lanes continue rendering, so lane 0's resonator tail must
  // remain independent while lane 1 builds its own feedback state.
  part->Process(state, patch, input, out, aux, kSamples);
  part->HostCopySympatheticFeedback(0, lane0, kSamples);
  float first_lane_energy = 0.0f;
  for (size_t i = 0; i < kSamples; ++i)
    first_lane_energy += lane0[i] * lane0[i];
  Require(first_lane_energy > 1.0e-12f,
          "first active lane should generate sympathetic feedback");

  state.note = 67.0f;
  state.strum = true;
  for (size_t i = 0; i < kSamples; ++i)
    input[i] = 0.06f * std::sin(static_cast<float>(i) * 0.113f + 0.7f);
  part->Process(state, patch, input, out, aux, kSamples);
  part->HostCopySympatheticFeedback(0, lane0, kSamples);
  part->HostCopySympatheticFeedback(1, lane1, kSamples);

  float energy0 = 0.0f, energy1 = 0.0f, difference = 0.0f;
  for (size_t i = 0; i < kSamples; ++i) {
    energy0 += lane0[i] * lane0[i];
    energy1 += lane1[i] * lane1[i];
    difference += std::fabs(lane0[i] - lane1[i]);
  }
  Require(energy0 > 1.0e-12f,
          "previous lane's resonator tail must keep its own feedback");
  Require(energy1 > 1.0e-12f,
          "new active lane should generate independent feedback");
  Require(difference > 1.0e-6f,
          "simultaneously live lane feedback buffers must not alias");
}
}
int main() {
  TestLaneFeedbackIsIndependent(rings::RESONATOR_MODEL_SYMPATHETIC_STRING);
  TestLaneFeedbackIsIndependent(
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED);
  std::puts("PASS: sympathetic and quantized-sympathetic feedback is lane-local");
  return 0;
}
