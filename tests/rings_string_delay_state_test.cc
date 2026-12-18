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
  std::printf("PASS: String main delay sumsq=%.9g stiffness sumsq=%.9g after zero-input rendering\n",
              main_energy, stiffness_energy);
  return 0;
}
