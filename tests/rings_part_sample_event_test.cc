// SPDX-License-Identifier: GPL-3.0-only
// One-voice Part-level routing for sample-positioned FMVoice and Plucker events.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "stmlib/utils/random.h"

namespace {
const size_t kBlock = rings::kMaxBlockSize;
const size_t kReverbWords = 32768;
void Require(bool ok, const char* why) {
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", why); std::exit(1); }
}
class Fixture {
 public:
  Fixture() { std::memset(storage_, 0, sizeof(storage_)); part_ = new (storage_) rings::Part(); }
  ~Fixture() { part_->~Part(); }
  rings::Part* get() { return part_; }
 private:
  alignas(rings::Part) unsigned char storage_[sizeof(rings::Part)];
  rings::Part* part_;
};
void RunModel(rings::ResonatorModel model, const char* label) {
  Fixture part;
  uint16_t reverb[kReverbWords] = {};\n  part.get()->Init(reverb);
  part.get()->set_model(model);
  part.get()->set_polyphony(1);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  float input[kBlock] = {}, out[kBlock], aux[kBlock];
  rings::StrumEvent event = {17, 1};
  stmlib::Random::Seed(0x12345678u);
  Require(part.get()->ProcessWithStrumEvents(
      state, patch, input, out, aux, kBlock, &event, 1),
      "single-voice Part rejected delayed FMVoice/Plucker event");
  bool response = false;
  for (size_t i = 0; i < kBlock; ++i) {
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "single-voice Part event produced non-finite output");
    if (i < event.sample_offset) {
      Require(out[i] == 0.0f && aux[i] == 0.0f,
              "single-voice Part event excited audio before its sample offset");
    } else {
      response = response || std::fabs(out[i]) > 1.0e-10f ||
                 std::fabs(aux[i]) > 1.0e-10f;
    }
  }
  Require(response, label);
}
}
int main() {
  RunModel(rings::RESONATOR_MODEL_FM_VOICE,
           "FMVoice Part event produced no post-offset response");
  RunModel(rings::RESONATOR_MODEL_STRING,
           "Plucker Part event produced no post-offset response");
  std::puts("One-voice Rings Part FMVoice/Plucker sample-event tests: PASS");
  return 0;
}
