// Compile/runtime smoke test for the generated TEST-only stmlib accessors.
// SPDX-License-Identifier: GPL-3.0-only
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "stmlib/dsp/filter.h"

namespace {
void RequireFinite(float value, const char* label) {
  if (!std::isfinite(value)) {
    std::fprintf(stderr, "FAIL: %s is not finite\n", label);
    std::exit(1);
  }
}
}  // namespace

int main() {
  float sample[4] = {1.0f, 0.25f, -0.5f, 0.125f};

  stmlib::DCBlocker dc;
  dc.Init(0.99f);
  dc.Process(sample, 4);
  RequireFinite(dc.HostPreviousInput(), "DCBlocker previous input");
  RequireFinite(dc.HostPreviousOutput(), "DCBlocker previous output");

  stmlib::OnePole one_pole;
  one_pole.Init();
  one_pole.Process<stmlib::FILTER_MODE_LOW_PASS>(sample, 4);
  RequireFinite(one_pole.HostState(), "OnePole state");

  stmlib::Svf svf;
  svf.Init();
  for (size_t i = 0; i < 4; ++i) {
    svf.Process<stmlib::FILTER_MODE_LOW_PASS>(sample[i]);
  }
  RequireFinite(svf.HostState1(), "Svf state 1");
  RequireFinite(svf.HostState2(), "Svf state 2");

  stmlib::NaiveSvf naive;
  naive.Init();
  for (size_t i = 0; i < 4; ++i) {
    naive.Process<stmlib::FILTER_MODE_LOW_PASS>(sample[i]);
  }
  RequireFinite(naive.HostLowPassState(), "NaiveSvf low-pass state");
  RequireFinite(naive.HostBandPassState(), "NaiveSvf band-pass state");

  std::puts("TEST-only stmlib filter-state accessors: PASS");
  return 0;
}
