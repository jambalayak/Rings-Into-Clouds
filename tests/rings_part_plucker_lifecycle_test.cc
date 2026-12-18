// SPDX-License-Identifier: GPL-3.0-only
// Real Part Plucker counter/comb lifecycle probe with generated TEST accessors.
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
    part_->Init();
    part_->set_model(rings::RESONATOR_MODEL_STRING);
    part_->set_polyphony(1);
  }
  ~Fixture() { part_->~Part(); }
  rings::Part* get() { return part_; }
 private:
  alignas(rings::Part) unsigned char storage_[sizeof(rings::Part)];
  rings::Part* part_;
};

void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

void Process(rings::Part* part, bool strum, float* out, float* aux) {
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  state.strum = strum;
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  float input[kSamples] = {};
  part->Process(state, patch, input, out, aux, kSamples);
  for (size_t i = 0; i < kSamples; ++i) {
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "Part output became non-finite");
  }
}
}

int main() {
  Fixture fixture;
  rings::Part* part = fixture.get();
  float out[kSamples], aux[kSamples];

  Process(part, true, out, aux);
  const double excited = part->HostPluckerVoiceStateSumSquares(0);
  const size_t remaining = part->HostPluckerVoiceRemainingSamples(0);
  Require(std::isfinite(excited) && excited > 0.0 && remaining > 0,
          "Plucker trigger did not create comb state and burst samples");

  part->set_bypass(true);
  Process(part, false, out, aux);
  Require(part->HostPluckerVoiceStateSumSquares(0) == excited &&
          part->HostPluckerVoiceRemainingSamples(0) == remaining,
          "bypass advanced Plucker state or burst counter");

  part->set_bypass(false);
  size_t blocks = 0;
  while (part->HostPluckerVoiceRemainingSamples(0) != 0 && blocks < 64) {
    Process(part, false, out, aux);
    ++blocks;
  }
  Require(part->HostPluckerVoiceRemainingSamples(0) == 0,
          "Plucker burst counter did not expire within bounded rendering");
  const double after_expiry = part->HostPluckerVoiceStateSumSquares(0);
  Require(std::isfinite(after_expiry) && after_expiry > 0.0,
          "Plucker comb/filter state was empty when burst counter expired");

  // Inactive model configuration must leave the Plucker storage untouched.
  part->set_model(rings::RESONATOR_MODEL_MODAL);
  Process(part, false, out, aux);
  const double inactive = part->HostPluckerVoiceStateSumSquares(0);
  Require(inactive == after_expiry,
          "inactive Plucker state changed during Modal configuration");

  // Returning to String configures Plucker::Init before the block is rendered.
  part->set_model(rings::RESONATOR_MODEL_STRING);
  Process(part, false, out, aux);
  const double reinitialized = part->HostPluckerVoiceStateSumSquares(0);
  Require(reinitialized == 0.0 &&
          part->HostPluckerVoiceRemainingSamples(0) == 0,
          "String reconfiguration did not clear Plucker state/counter");

  std::printf("PASS: Part Plucker state %.9g; bypass froze counter %zu; burst expired after %zu blocks with state %.9g; inactive model retained it; String re-Init cleared it\n",
              excited, remaining, blocks, after_expiry);
  return 0;
}
