// SPDX-License-Identifier: GPL-3.0-only
// Host-only check of incremental energy accounting on real Rings String writes.
#include <cmath>
#include <cstdio>
#include "rings/dsp/string.h"
#include "stmlib/utils/random.h"

static bool Check(const char *label, const rings::String& string) {
  const double main_scan = string.HostMainDelaySumSquares();
  const double stiff_scan = string.HostStiffnessDelaySumSquares();
  const double main_roll = string.HostMainDelayRollingEnergy();
  const double stiff_roll = string.HostStiffnessDelayRollingEnergy();
  const double main_tol = 1e-12 + 2e-10 * std::fabs(main_scan);
  const double stiff_tol = 1e-12 + 2e-10 * std::fabs(stiff_scan);
  if (!std::isfinite(main_scan) || !std::isfinite(stiff_scan) ||
      !std::isfinite(main_roll) || !std::isfinite(stiff_roll) ||
      std::fabs(main_scan - main_roll) > main_tol ||
      std::fabs(stiff_scan - stiff_roll) > stiff_tol) {
    std::fprintf(stderr,
        "FAIL: %s main rolling=%.17g scan=%.17g; stiffness rolling=%.17g scan=%.17g\n",
        label, main_roll, main_scan, stiff_roll, stiff_scan);
    return false;
  }
  return true;
}

static bool RunFixture(bool dispersion) {
  rings::String string;
  string.Init(dispersion);
  string.set_frequency(220.0f / 48000.0f);
  string.set_dispersion(dispersion ? 0.65f : 0.0f);
  stmlib::Random::Seed(dispersion ? 0x52494331u : 0x52494332u);

  float in[64] = {};
  float out[64] = {};
  float aux[64] = {};
  for (size_t block = 0; block < 1200; ++block) {
    for (size_t i = 0; i < 64; ++i) {
      in[i] = 0.0f;
      out[i] = 0.0f;
      aux[i] = 0.0f;
    }
    if (block == 0) in[0] = 1.0f;
    if (block == 180) in[17] = -0.37f;
    if (block == 520) in[31] = 0.19f;

    // Exercise supported live changes while delay state is retained.
    if (block == 240) {
      string.set_frequency(330.0f / 48000.0f, 0.2f);
      string.set_position(0.31f);
      string.set_brightness(0.83f);
      string.set_damping(0.91f);
      string.set_dispersion(dispersion ? 0.82f : 0.0f);
    }
    if (block == 700) {
      string.set_frequency(110.0f / 48000.0f, 0.15f);
      string.set_position(0.72f);
      string.set_brightness(0.42f);
      string.set_damping(0.58f);
      string.set_dispersion(dispersion ? 0.18f : 0.0f);
    }
    string.Process(in, out, aux, 64);
    if ((block % 7) == 0 && !Check(dispersion ? "dispersion" : "plain", string))
      return false;
  }
  return Check(dispersion ? "dispersion final" : "plain final", string);
}

int main() {
  if (!RunFixture(false) || !RunFixture(true)) return 1;
  std::puts("PASS: rolling energy matches full scans for real Rings String main/stiffness writes, including dispersion Allpass, wraparound, zero-input tails and live parameter changes.");
  return 0;
}
