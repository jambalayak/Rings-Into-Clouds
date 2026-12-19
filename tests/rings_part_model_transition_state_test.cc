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

extern "C" double RingsHostModalPostConfigureState(int voice);
extern "C" float RingsHostFMVoicePostConfigurePreviousSample(int voice);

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
  const float fm_previous_sample_post_init =
      RingsHostFMVoicePostConfigurePreviousSample(0);
  Require(std::isfinite(modal_retained) && modal_retained == modal_excited,
          "inactive Modal state changed during FM configuration");
  // FMVoice::Init() zeros dynamic state, but the first Process() in the
  // same Part block advances its FM smoothing state. Do not require an exact
  // zero after that block; require a finite, non-negative post-init state.
  Require(std::isfinite(fm_initial) && fm_initial >= 0.0,
          "FMVoice post-configuration state became non-finite");
  Require(fm_previous_sample_post_init == 0.0f,
          "FMVoice Part configuration did not clear previous_sample before processing");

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
  const double modal_post_init = RingsHostModalPostConfigureState(0);
  Require(std::isfinite(modal_reinitialized) && modal_reinitialized >= 0.0,
          "Modal post-reconfiguration state became non-finite");
  Require(modal_post_init == 0.0,
          "Modal Init did not clear captured per-mode SVF state before rendering");

  std::printf("PASS: Modal state %.9g retained while FM configured; FM %.9g -> %.9g; FM previous_sample post-Init %.9g; Modal post-Init snapshot %.9g, post-block %.9g\n",
              modal_excited, fm_initial, fm_excited,
              static_cast<double>(fm_previous_sample_post_init),
              modal_post_init, modal_reinitialized);
}

void TestPolyphonyReductionAndReExpansion() {
  PartFixture fixture;
  rings::Part* part = fixture.get();
  float out[kSamples], aux[kSamples];

  part->set_polyphony(2);
  Render(part, true, out, aux);   // first strum selects voice 1
  Render(part, true, out, aux);   // second strum selects voice 0
  const double voice1_excited = part->HostResonatorVoiceStateSumSquares(1);
  Require(std::isfinite(voice1_excited) && voice1_excited > 0.0,
          "second Modal voice did not acquire resonator state");

  part->set_polyphony(1);
  const double after_reduce_setter = part->HostResonatorVoiceStateSumSquares(1);
  Require(after_reduce_setter == voice1_excited,
          "polyphony reduction setter changed inactive voice storage");
  Render(part, false, out, aux);
  const double while_inactive = part->HostResonatorVoiceStateSumSquares(1);
  Require(while_inactive == voice1_excited,
          "inactive voice storage changed while polyphony was reduced");

  part->set_polyphony(2);
  const double before_reconfigure = part->HostResonatorVoiceStateSumSquares(1);
  Require(before_reconfigure == voice1_excited,
          "polyphony expansion setter changed retained voice before Process");
  Render(part, false, out, aux);
  const double post_init_voice1 = RingsHostModalPostConfigureState(1);
  const double after_reconfigure = part->HostResonatorVoiceStateSumSquares(1);
  Require(post_init_voice1 == 0.0,
          "re-expanded Modal voice was not zero immediately after Init");
  Require(std::isfinite(after_reconfigure) && after_reconfigure >= 0.0,
          "re-expanded voice state became non-finite");
  Require(std::fabs(after_reconfigure - voice1_excited) > 1.0e-12,
          "re-expanded voice did not change during destination reconfiguration/render");

  std::printf("PASS: Modal voice 1 %.9g retained through reduction/inactive block; expansion setter retained it, next Init snapshot %.9g, post-block %.9g\n",
              voice1_excited, post_init_voice1, after_reconfigure);
}

}

int main() {
  TestModalToFmAndBack();
  TestPolyphonyReductionAndReExpansion();
  return 0;
}
