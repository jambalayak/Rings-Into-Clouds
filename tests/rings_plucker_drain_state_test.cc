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
  size_t blocks = 0;
  while (plucker.HostRemainingSamples() != 0 && rendered < 100000u) {
    plucker.Process(block, sizeof(block) / sizeof(block[0]));
    rendered += sizeof(block) / sizeof(block[0]);
    ++blocks;
    const double rolling = plucker.HostCombRollingEnergy();
    const double scanned = plucker.HostCombSumSquares();
    const double tolerance = 1.0e-9 + 2.0e-10 * std::fabs(scanned);
    if (!std::isfinite(rolling) || std::fabs(rolling - scanned) > tolerance) {
      std::fprintf(stderr,
                   "FAIL: Plucker rolling comb energy %.12g differs from scan %.12g at block %lu\\n",
                   rolling, scanned, static_cast<unsigned long>(blocks));
      return 1;
    }
  }
  if (plucker.HostRemainingSamples() != 0) {
    std::fprintf(stderr, "FAIL: Plucker noise counter did not expire\n");
    return 1;
  }
  // Keep rendering with no new trigger after the logical burst has ended.
  for (size_t tail = 0; tail < 32; ++tail) {
    plucker.Process(block, sizeof(block) / sizeof(block[0]));
    ++blocks;
    rendered += sizeof(block) / sizeof(block[0]);
    const double rolling = plucker.HostCombRollingEnergy();
    const double scanned = plucker.HostCombSumSquares();
    const double tolerance = 1.0e-9 + 2.0e-10 * std::fabs(scanned);
    if (!std::isfinite(rolling) || std::fabs(rolling - scanned) > tolerance) {
      std::fprintf(stderr,
                   "FAIL: Plucker tail rolling energy %.12g differs from scan %.12g at block %lu\\n",
                   rolling, scanned, static_cast<unsigned long>(blocks));
      return 1;
    }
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
