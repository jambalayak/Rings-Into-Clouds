// SPDX-License-Identifier: GPL-3.0-only
// Verify each supported Rings model renders with independent voice scratch.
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
  Fixture() {
    std::memset(storage_, 0, sizeof(storage_));
    part_ = new (storage_) rings::Part();
  }
  ~Fixture() { part_->~Part(); }
  rings::Part* get() { return part_; }
 private:
  alignas(rings::Part) unsigned char storage_[sizeof(rings::Part)];
  rings::Part* part_;
};
void Run(rings::ResonatorModel model, const char* label) {
  Fixture fixture;
  uint16_t reverb[kReverbWords] = {};
  fixture.get()->Init(reverb);
  fixture.get()->set_model(model);
  fixture.get()->set_polyphony(2);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.strum = true;
  state.note = 60.0f;
  state.chord = 4;
  float input[kBlock] = {}, out[kBlock], aux[kBlock];
  stmlib::Random::Seed(0x52494331u);
  fixture.get()->Process(state, patch, input, out, aux, kBlock);
  Require(fixture.get()->voice_peak(0) == 0.0f,
          "inactive voice reported another voice's output");
  Require(std::isfinite(fixture.get()->voice_peak(1)) &&
          fixture.get()->voice_peak(1) > 0.0f,
          "active voice output peak was not measured");
  Require(fixture.get()->voice_peak(-1) == 0.0f &&
          fixture.get()->voice_peak(2) == 0.0f,
          "out-of-range voice peak query was not silent");
  bool audible = false;
  for (size_t i = 0; i < kBlock; ++i) {
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "two-voice render produced non-finite output");
    audible = audible || std::fabs(out[i]) > 1.0e-10f ||
              std::fabs(aux[i]) > 1.0e-10f;
  }
  Require(audible, label);

  // Strum the other slot on the next full block. The first resonator must
  // continue rendering its tail while the second slot receives excitation.
  state.note = 67.0f;
  fixture.get()->Process(state, patch, input, out, aux, kBlock);
  Require(std::isfinite(fixture.get()->voice_peak(0)) &&
          fixture.get()->voice_peak(0) > 0.0f,
          "second voice did not produce an independent excitation");
  Require(std::isfinite(fixture.get()->voice_peak(1)) &&
          fixture.get()->voice_peak(1) > 0.0f,
          "first voice tail did not continue beside the second excitation");
  for (size_t i = 0; i < kBlock; ++i) {
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "overlapping two-voice render produced non-finite output");
  }
}
}
int main() {
  Run(rings::RESONATOR_MODEL_MODAL, "Modal two-voice render was silent");
  Run(rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      "Sympathetic two-voice render was silent");
  Run(rings::RESONATOR_MODEL_STRING, "String two-voice render was silent");
  Run(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice two-voice render was silent");
  Run(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
      "Quantized Sympathetic two-voice render was silent");
  std::puts("Rings per-voice scratch/two-voice model render tests: PASS");
  return 0;
}
