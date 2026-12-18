// SPDX-License-Identifier: GPL-3.0-only
// Real Part shared-state progression test using generated TEST-only accessors.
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
            "Part output became non-finite");
  }
}

void TestStringDcBlocker() {
  PartFixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(rings::RESONATOR_MODEL_STRING);
  rings::PerformanceState state = {};
  state.internal_exciter = false;
  state.note = 60.0f;
  state.chord = 4;
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  float input[kSamples] = {};
  float out[kSamples], aux[kSamples];
  input[kSamples - 1] = 0.75f;
  part->Process(state, patch, input, out, aux, kSamples);
  const double excited = part->HostSharedDcBlockerStateSumSquares();
  Require(std::isfinite(excited) && excited > 0.0,
          "String Part DCBlocker did not retain transient state");

  part->set_bypass(true);
  std::memset(input, 0, sizeof(input));
  part->Process(state, patch, input, out, aux, kSamples);
  const double bypassed = part->HostSharedDcBlockerStateSumSquares();
  Require(bypassed == excited,
          "bypass unexpectedly advanced String DCBlocker state");

  part->set_bypass(false);
  part->Process(state, patch, input, out, aux, kSamples);
  const double drained = part->HostSharedDcBlockerStateSumSquares();
  Require(std::isfinite(drained) && drained >= 0.0 && drained != excited,
          "non-bypassed zero-input render did not advance String DCBlocker state");
  std::printf("PASS: String Part DCBlocker state excited %.9g, bypass froze %.9g, zero-input render advanced to %.9g\\n",
              excited, bypassed, drained);
}

}

int main() {
  TestStringDcBlocker();
  PartFixture fixture;
  rings::Part* part = fixture.get();
  float out[kSamples], aux[kSamples];

  Render(part, true, out, aux);
  const double excited = part->HostSharedExcitationFilterSumSquares();
  Require(std::isfinite(excited) && excited > 0.0,
          "Part excitation filter did not retain transient state");

  part->set_bypass(true);
  Render(part, false, out, aux);
  const double bypassed = part->HostSharedExcitationFilterSumSquares();
  Require(bypassed == excited,
          "bypass unexpectedly advanced shared excitation-filter state");

  part->set_bypass(false);
  Render(part, false, out, aux);
  const double drained = part->HostSharedExcitationFilterSumSquares();
  Require(std::isfinite(drained) && drained >= 0.0 && drained != excited,
          "non-bypassed zero-input render did not advance shared filter state");

  const double note_state = part->HostNoteFilterStateSumSquares();
  const float limiter_peak = part->HostLimiterPeak();
  Require(std::isfinite(note_state) && std::isfinite(limiter_peak),
          "Part shared NoteFilter/Limiter state is non-finite");

  std::printf("PASS: Part shared excitation state excited %.9g, bypass froze %.9g, zero-input render advanced to %.9g; NoteFilter %.9g limiter %.9g\n",
              excited, bypassed, drained, note_state, limiter_peak);
  return 0;
}
