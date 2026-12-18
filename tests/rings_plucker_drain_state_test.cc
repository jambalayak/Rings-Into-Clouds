#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "rings/dsp/plucker.h"
#include "stmlib/utils/random.h"

int main() {
  rings::Plucker plucker;
  plucker.Init();
  stmlib::Random::Seed(0x52494331u);
  plucker.Trigger(0.02f, 0.12f, 0.35f);

  float block[64] = {};
  size_t rendered = 0;
  while (plucker.HostRemainingSamples() != 0 && rendered < 100000u) {
    plucker.Process(block, sizeof(block) / sizeof(block[0]));
    rendered += sizeof(block) / sizeof(block[0]);
  }
  if (plucker.HostRemainingSamples() != 0) {
    std::fprintf(stderr, "FAIL: Plucker noise counter did not expire\n");
    return 1;
  }
  const double comb_energy = plucker.HostCombSumSquares();
  if (!(comb_energy > 0.0) || !std::isfinite(comb_energy)) {
    std::fprintf(stderr, "FAIL: no finite comb state remained at counter expiry\n");
    return 1;
  }
  std::printf("PASS: remaining_samples_ expired after %lu samples; comb sumsq=%.9g\n",
              static_cast<unsigned long>(rendered), comb_energy);
  return 0;
}
