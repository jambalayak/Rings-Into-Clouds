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
void TestLaneFeedbackIsIndependent() {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(rings::RESONATOR_MODEL_SYMPATHETIC_STRING);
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
  part->Process(state, patch, input, out, aux, kSamples);
  part->HostCopySympatheticFeedback(0, lane0, kSamples);
  part->HostCopySympatheticFeedback(1, lane1, kSamples);
  float energy0 = 0.0f, energy1 = 0.0f, difference = 0.0f;
  for (size_t i = 0; i < kSamples; ++i) {
    energy0 += lane0[i] * lane0[i];
    energy1 += lane1[i] * lane1[i];
    difference += std::fabs(lane0[i] - lane1[i]);
  }
  Require(energy0 > 1.0e-12f, "active lane should generate sympathetic feedback");
  Require(difference > 1.0e-6f, "lane feedback buffers must not alias");
  Require(energy1 < 1.0e-12f, "inactive lane must not receive active lane excitation");
}
}
int main() {
  TestLaneFeedbackIsIndependent();
  std::puts("PASS: sympathetic feedback is lane-local");
  return 0;
}
