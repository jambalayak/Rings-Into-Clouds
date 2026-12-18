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
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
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
  const double initial = RingsHostStringPostConfigureState(0);
  Require(std::isfinite(initial) && initial > 0.0,
          "String/LFO post-configure state was not captured");

  Process(part, true, out, aux);
  const double excited = part->HostStringStateSumSquares();
  Require(std::isfinite(excited) && excited > 0.0,
          "String-family render did not retain finite state");

  part->set_bypass(true);
  Process(part, false, out, aux);
  const double bypassed = part->HostStringStateSumSquares();
  Require(bypassed == excited, "bypass advanced String/LFO state");

  part->set_bypass(false);
  Process(part, false, out, aux);
  const double rendered = part->HostStringStateSumSquares();
  Require(std::isfinite(rendered) && rendered != excited,
          "non-bypassed zero-input render did not advance String/LFO state");

  part->set_model(rings::RESONATOR_MODEL_MODAL);
  Process(part, false, out, aux);
  const double inactive = part->HostStringStateSumSquares();
  Require(inactive == rendered, "inactive String/LFO state changed in Modal mode");

  part->set_model(rings::RESONATOR_MODEL_STRING);
  Process(part, false, out, aux);
  const double reinitialized = RingsHostStringPostConfigureState(0);
  Require(std::isfinite(reinitialized) && reinitialized == initial,
          "String/LFO state did not return to deterministic post-Init snapshot");

  std::printf("PASS: String/LFO state initial %.9g; render %.9g; bypass froze %.9g; zero-input render %.9g; inactive retained %.9g; String re-Init snapshot %.9g\n",
              initial, excited, bypassed, rendered, inactive, reinitialized);
  return 0;
}
