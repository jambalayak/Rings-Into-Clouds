// SPDX-License-Identifier: GPL-3.0-only
// Host-only rolling-energy test. No firmware or upstream DSP source is modified.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include "tests/rolling_delay_energy.h"

static bool Close(double a, double b, double abs_tol, double rel_tol) {
  const double diff = std::fabs(a - b);
  return diff <= abs_tol + rel_tol * std::fabs(b);
}

static bool Check(const char *name, RollingDelayEnergy *tracker,
                  double abs_tol, double rel_tol) {
  const double scan = tracker->FullScanEnergy();
  if (!std::isfinite(tracker->energy()) ||
      !Close(tracker->energy(), scan, abs_tol, rel_tol)) {
    std::printf("FAIL: %s rolling=%.17g scan=%.17g diff=%.9g\n",
                name, tracker->energy(), scan,
                std::fabs(tracker->energy() - scan));
    return false;
  }
  return true;
}

int main() {
  bool ok = true;
  RollingDelayEnergy line(257u);

  // Empty and reset state.
  ok &= Check("initial", &line, 1e-15, 1e-12);
  for (size_t i = 0; i < 257u; ++i) line.Write((i & 1u) ? 0.75f : -0.5f);
  ok &= Check("filled", &line, 1e-12, 1e-12);

  // Repeated wraparound with alternating magnitudes and long low-level tails.
  uint32_t rng = 0x52494331u;
  for (uint32_t i = 0; i < 2000000u; ++i) {
    rng = rng * 1664525u + 1013904223u;
    float x = (static_cast<float>(rng >> 8) / 16777216.0f) * 2.0f - 1.0f;
    if ((i % 997u) < 800u) x *= 1e-4f;
    else x *= 0.9f;
    line.Write(x);
    if ((i % 4093u) == 0u) ok &= Check("wrap/drift", &line, 1e-10, 2e-10);
  }
  ok &= Check("final drift", &line, 1e-10, 2e-10);

  // Non-finite writes are sanitized to zero; replacing an old sample removes
  // its previous contribution from the rolling total.
  line.Write(std::numeric_limits<float>::quiet_NaN());
  line.Write(std::numeric_limits<float>::infinity());
  line.Write(-std::numeric_limits<float>::infinity());
  ok &= Check("non-finite input", &line, 1e-10, 2e-10);

  line.Reset();
  ok &= Check("reset", &line, 1e-15, 1e-12);
  if (line.write_ptr() != 0u) {
    std::puts("FAIL: reset did not restore write pointer");
    ok = false;
  }

  // Refill after reset and ensure every old slot is replaced correctly.
  for (size_t i = 0; i < line.size() * 3u; ++i) {
    line.Write(i < line.size() ? 0.25f : 0.0f);
    if ((i % 31u) == 0u) ok &= Check("post-reset refill", &line, 1e-12, 1e-12);
  }
  ok &= Check("post-reset drained", &line, 1e-12, 1e-12);

  if (!ok) return 1;
  std::puts("PASS: rolling delay energy matches full-buffer scan across wraparound, long drift run, non-finite writes and reset.");
  return 0;
}
