#include <cmath>
#include <cstdio>
#include "rings/dsp/string.h"
#include "stmlib/utils/random.h"

int main() {
  rings::String string;
  string.Init(true);
  stmlib::Random::Seed(0x52494331u);

  float in[64] = {};
  float out[64] = {};
  float aux[64] = {};
  in[0] = 1.0f;
  string.Process(in, out, aux, 64);

  for (size_t block = 0; block < 8; ++block) {
    for (size_t i = 0; i < 64; ++i) {
      in[i] = 0.0f;
      out[i] = 0.0f;
      aux[i] = 0.0f;
    }
    string.Process(in, out, aux, 64);
  }

  const double main_energy = string.HostMainDelaySumSquares();
  const double stiffness_energy = string.HostStiffnessDelaySumSquares();
  if (!(main_energy > 0.0) || !std::isfinite(main_energy)) {
    std::fprintf(stderr, "FAIL: String main delay has no finite stored energy\n");
    return 1;
  }
  if (!(stiffness_energy > 0.0) || !std::isfinite(stiffness_energy)) {
    std::fprintf(stderr, "FAIL: String stiffness delay has no finite stored energy\n");
    return 1;
  }
  const double internal_before = string.HostControlStateSumSquares();
  if (!std::isfinite(internal_before) || internal_before <= 0.0) {
    std::fprintf(stderr, "FAIL: String internal filter/interpolation state is invalid\\n");
    return 1;
  }

  // Change several live parameters while retained delay energy is present.
  // The next render should interpolate/control the state, not reinitialize it.
  string.set_frequency(330.0f / 48000.0f, 0.2f);
  string.set_dispersion(0.65f);
  string.set_brightness(0.82f);
  string.set_damping(0.91f);
  string.set_position(0.35f);
  for (size_t i = 0; i < 64; ++i) {
    in[i] = out[i] = aux[i] = 0.0f;
  }
  string.Process(in, out, aux, 64);
  const double internal_after = string.HostControlStateSumSquares();
  const double main_after = string.HostMainDelaySumSquares();
  const double stiffness_after = string.HostStiffnessDelaySumSquares();
  if (!std::isfinite(internal_after) || !std::isfinite(main_after) ||
      !std::isfinite(stiffness_after) || main_after <= 0.0 ||
      stiffness_after <= 0.0 || internal_after == internal_before) {
    std::fprintf(stderr, "FAIL: String parameter-change state did not advance finitely\\n");
    return 1;
  }
  std::printf("PASS: String delays main=%.9g stiffness=%.9g; internal state %.9g -> %.9g after parameter changes\\n",\n              main_after, stiffness_after, internal_before, internal_after);\n  return 0;
}
