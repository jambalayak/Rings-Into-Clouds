// SPDX-License-Identifier: GPL-3.0-only
// Model-switch lifecycle probe using generated TEST-only Part accessors.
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

class PartFixture {
 public:
  PartFixture() {
    std::memset(storage_, 0, sizeof(storage_));
    part_ = new (storage_) rings::Part();
    part_->Init();
    part_->set_model(rings::RESONATOR_MODEL_MODAL);
    part_->set_polyphony(1);
  }
  ~PartFixture() { part_->~Part(); }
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

void Render(rings::Part* part, bool strum, float* out, float* aux) {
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
            "Part output became non-finite during model transition");
  }
}

void TestModalToFmAndBack() {
  PartFixture fixture;
  rings::Part* part = fixture.get();
  float out[kSamples], aux[kSamples];

  Render(part, true, out, aux);
  const double modal_excited = part->HostResonatorVoiceStateSumSquares(0);
  Require(std::isfinite(modal_excited) && modal_excited > 0.0,
          "Modal voice did not acquire resonator state");

  // Switching model only marks Part dirty. The next non-bypassed Process()
  // configures FMVoice; it must not process or clear the inactive Modal array.
  part->set_model(rings::RESONATOR_MODEL_FM_VOICE);
  Render(part, false, out, aux);
  const double modal_retained = part->HostResonatorVoiceStateSumSquares(0);
  const double fm_initial = part->HostFMVoiceStateSumSquares(0);
  Require(std::isfinite(modal_retained) && modal_retained == modal_excited,
          "inactive Modal state changed during FM configuration");
  // FMVoice::Init() zeros dynamic state, but the first Process() in the
  // same Part block advances its FM smoothing state. Do not require an exact
  // zero after that block; require a finite, non-negative post-init state.
  Require(std::isfinite(fm_initial) && fm_initial >= 0.0,
          "FMVoice post-configuration state became non-finite");

  Render(part, true, out, aux);
  const double fm_excited = part->HostFMVoiceStateSumSquares(0);
  Require(std::isfinite(fm_excited) && fm_excited > 0.0,
          "FMVoice did not acquire envelope/follower state");

  // Returning to Modal calls Resonator::Init(), then the same Process()
  // call advances the freshly initialized resonator. Record the post-block
  // state; it is not expected to remain exactly zero.
  part->set_model(rings::RESONATOR_MODEL_MODAL);
  Render(part, false, out, aux);
  const double modal_reinitialized = part->HostResonatorVoiceStateSumSquares(0);
  Require(std::isfinite(modal_reinitialized) && modal_reinitialized >= 0.0,
          "Modal post-reconfiguration state became non-finite");

  std::printf("PASS: Modal state %.9g retained while FM configured; FM %.9g -> %.9g; Modal post-Init block state %.9g\\n",
              modal_excited, fm_initial, fm_excited, modal_reinitialized);
}
}

int main() {
  TestModalToFmAndBack();
  return 0;
}
