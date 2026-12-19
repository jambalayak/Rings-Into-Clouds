// SPDX-License-Identifier: GPL-3.0-only
// Generated-copy TEST accessors only; no production source is modified.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"

extern "C" double RingsHostStringPostConfigureState(int voice);
extern "C" double RingsHostStringDelayPostConfigureState();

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
  if (!ok) { std::fprintf(stderr, "FAIL: %s\\n", message); std::exit(1); }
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
  for (size_t i = 0; i < kSamples; ++i)
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]), "non-finite Part output");
}
}

int main() {
  Fixture fixture;
  rings::Part* part = fixture.get();
  float out[kSamples], aux[kSamples];

  Process(part, false, out, aux);
  double initial_lfo[8];
  for (int i = 0; i < 8; ++i) {
    initial_lfo[i] = RingsHostStringPostConfigureState(i);
    Require(std::isfinite(initial_lfo[i]) && initial_lfo[i] > 0.0,
            "String/LFO post-configure snapshot missing for one of eight slots");
  }
  const double initial = initial_lfo[0];
  const double initial_delay = RingsHostStringDelayPostConfigureState();
  Require(std::isfinite(initial_delay) && initial_delay == 0.0,
          "fresh String configuration did not clear main/stiffness delay buffers");

  Process(part, true, out, aux);
  const double excited = part->HostStringStateSumSquares();
  const double excited_delay = part->HostStringDelayStateSumSquares();
  Require(std::isfinite(excited_delay) && excited_delay > initial_delay,
          "String strum did not excite main/stiffness delay storage");
  Require(std::isfinite(excited) && excited > 0.0,
          "String-family render did not retain finite state");

  part->set_bypass(true);
  Process(part, false, out, aux);
  const double bypassed = part->HostStringStateSumSquares();
  const double bypassed_delay = part->HostStringDelayStateSumSquares();
  Require(bypassed == excited, "bypass advanced String/LFO state");
  Require(bypassed_delay == excited_delay, "bypass advanced String delay storage");

  part->set_bypass(false);
  Process(part, false, out, aux);
  const double rendered = part->HostStringStateSumSquares();
  const double rendered_delay = part->HostStringDelayStateSumSquares();
  Require(std::isfinite(rendered) && rendered != excited,
          "non-bypassed zero-input render did not advance String/LFO state");

  part->set_model(rings::RESONATOR_MODEL_MODAL);
  Process(part, false, out, aux);
  const double inactive = part->HostStringStateSumSquares();
  const double inactive_delay = part->HostStringDelayStateSumSquares();
  Require(inactive == rendered, "inactive String/LFO state changed in Modal mode");
  Require(inactive_delay == rendered_delay, "inactive String delay state changed in Modal mode");

  part->set_model(rings::RESONATOR_MODEL_STRING);
  Process(part, false, out, aux);
  const double reinitialized = RingsHostStringPostConfigureState(0);
  const double reinitialized_delay = RingsHostStringDelayPostConfigureState();
  for (int i = 0; i < 8; ++i) {
    const double value = RingsHostStringPostConfigureState(i);
    Require(std::isfinite(value) && value == initial_lfo[i],
            "one of eight String/LFO slots did not return to its post-Init snapshot");
  }
  Require(std::isfinite(reinitialized) && reinitialized == initial,
          "String/LFO state did not return to deterministic post-Init snapshot");
  Require(std::isfinite(reinitialized_delay) && reinitialized_delay == 0.0,
          "String reconfiguration did not clear all eight slots' delay buffers");

  std::printf("PASS: eight String/LFO slots captured and reinitialised; String state %.9g -> %.9g; bypass froze %.9g; inactive retained %.9g; delay state reset to %.9g\\n",
              excited, rendered, bypassed, inactive, reinitialized_delay);
  return 0;
}
