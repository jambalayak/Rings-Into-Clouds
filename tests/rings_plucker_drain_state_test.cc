// SPDX-License-Identifier: GPL-3.0-only
// Host-only Plucker state/output comparison after the noise burst expires.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "rings/dsp/plucker.h"
#include "stmlib/utils/random.h"

namespace {
const size_t kBlockSize = 64;
const size_t kTailBlocks = 32;

bool CheckRolling(const rings::Plucker& plucker, size_t block) {
  const double rolling = plucker.HostCombRollingEnergy();
  const double scanned = plucker.HostCombSumSquares();
  const double tolerance = 1.0e-9 + 2.0e-10 * std::fabs(scanned);
  if (!std::isfinite(rolling) || !std::isfinite(scanned) ||
      std::fabs(rolling - scanned) > tolerance) {
    std::fprintf(stderr,
        "FAIL: Plucker rolling comb energy %.12g differs from scan %.12g at block %lu\n",
        rolling, scanned, static_cast<unsigned long>(block));
    return false;
  }
  return true;
}

struct OutputStats {
  double energy;
  double peak;
  size_t samples;
};

void Accumulate(const float* output, OutputStats* stats) {
  for (size_t i = 0; i < kBlockSize; ++i) {
    const double sample = static_cast<double>(output[i]);
    stats->energy += sample * sample;
    const double magnitude = std::fabs(sample);
    if (magnitude > stats->peak) stats->peak = magnitude;
    ++stats->samples;
  }
}
}  // namespace

int main() {
  rings::Plucker plucker;
  plucker.Init();
  stmlib::Random::Seed(0x52494331u);
  plucker.Trigger(0.02f, 0.12f, 0.35f);

  float block[kBlockSize] = {};
  OutputStats burst_output = {};
  size_t rendered = 0;
  size_t blocks = 0;
  while (plucker.HostRemainingSamples() != 0 && rendered < 100000u) {
    for (size_t i = 0; i < kBlockSize; ++i) block[i] = 0.0f;
    plucker.Process(block, kBlockSize);
    Accumulate(block, &burst_output);
    rendered += kBlockSize;
    ++blocks;
    if (!CheckRolling(plucker, blocks)) return 1;
  }
  if (plucker.HostRemainingSamples() != 0) {
    std::fprintf(stderr, "FAIL: Plucker noise counter did not expire\n");
    return 1;
  }

  const double comb_at_expiry = plucker.HostCombSumSquares();
  const double state_at_expiry = plucker.HostStateSumSquares();
  const double svf_at_expiry = state_at_expiry - comb_at_expiry;
  if (!(comb_at_expiry > 0.0) || !std::isfinite(comb_at_expiry) ||
      !std::isfinite(state_at_expiry) || svf_at_expiry < -1.0e-12) {
    std::fprintf(stderr,
        "FAIL: invalid Plucker state at burst expiry: comb %.12g combined %.12g\n",
        comb_at_expiry, state_at_expiry);
    return 1;
  }

  // The excitation counter is now zero. Continue processing zero input and
  // compare stored comb+SVF state with the actual output tail.
  OutputStats tail_output = {};
  double max_comb_energy = 0.0;
  double max_state_energy = 0.0;
  for (size_t tail = 0; tail < kTailBlocks; ++tail) {
    for (size_t i = 0; i < kBlockSize; ++i) block[i] = 0.0f;
    plucker.Process(block, kBlockSize);
    Accumulate(block, &tail_output);
    ++blocks;
    rendered += kBlockSize;
    if (!CheckRolling(plucker, blocks)) return 1;
    const double comb = plucker.HostCombSumSquares();
    const double state = plucker.HostStateSumSquares();
    if (!std::isfinite(state) || state + 1.0e-12 < comb) {
      std::fprintf(stderr,
          "FAIL: combined Plucker state %.12g under-reports comb %.12g\n",
          state, comb);
      return 1;
    }
    if (comb > max_comb_energy) max_comb_energy = comb;
    if (state > max_state_energy) max_state_energy = state;
  }

  const double tail_rms = tail_output.samples
      ? std::sqrt(tail_output.energy / static_cast<double>(tail_output.samples))
      : 0.0;
  if (!std::isfinite(tail_output.energy) || !std::isfinite(tail_rms) ||
      !std::isfinite(tail_output.peak) || !(tail_output.energy > 0.0) ||
      !(tail_output.peak > 0.0) || !(state_at_expiry > 0.0) ||
      !(max_state_energy > 0.0)) {
    std::fprintf(stderr,
        "FAIL: expected measurable Plucker state/output tail after counter expiry; "
        "state %.9g, output energy %.9g, RMS %.9g, peak %.9g\n",
        state_at_expiry, tail_output.energy, tail_rms, tail_output.peak);
    return 1;
  }

  std::printf(
      "PASS: Plucker burst counter expired after %lu samples; at expiry comb=%.9g, combined comb+SVF=%.9g (SVF component %.9g). "
      "Next %lu zero-input samples: output RMS=%.9g peak=%.9g, output energy=%.9g; "
      "max tail comb=%.9g combined state=%.9g. Rolling comb energy matched full scans throughout.\n",
      static_cast<unsigned long>(rendered - kTailBlocks * kBlockSize),
      comb_at_expiry, state_at_expiry, svf_at_expiry,
      static_cast<unsigned long>(tail_output.samples), tail_rms,
      tail_output.peak, tail_output.energy, max_comb_energy, max_state_energy);
  return 0;
}
