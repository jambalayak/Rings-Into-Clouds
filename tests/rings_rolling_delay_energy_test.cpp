// SPDX-License-Identifier: GPL-3.0-only
// Host-only rolling-energy test against pinned upstream stmlib DelayLine.
#include <cmath>
#include <cstdio>
#include <limits>
#include "tests/rolling_delay_energy.h"
#include "stmlib/dsp/delay_line.h"

static bool Close(double a, double b, double abs_tol, double rel_tol) {
  const double diff = std::fabs(a - b);
  return diff <= abs_tol + rel_tol * std::fabs(b);
}

static bool CheckTracker(const char *name, RollingDelayEnergy *tracker,
                         double abs_tol, double rel_tol) {
  const double scan = tracker->FullScanEnergy();
  if (!std::isfinite(tracker->energy()) ||
      !Close(tracker->energy(), scan, abs_tol, rel_tol)) {
    std::printf("FAIL: %s rolling=%.17g scan=%.17g diff=%.9g\\n",
                name, tracker->energy(), scan,
                std::fabs(tracker->energy() - scan));
    return false;
  }
  return true;
}

static bool CheckUpstream(const char *name, RollingDelayEnergy *tracker,
                          const stmlib::DelayLine<float, 257u> *line) {
  double scan = 0.0;
  for (size_t i = 0; i < 257u; ++i) {
    const double sample = line->Read(i);
    scan += sample * sample;
  }
  if (!std::isfinite(tracker->energy()) ||
      !Close(tracker->energy(), scan, 1e-10, 2e-10)) {
    std::printf("FAIL: %s rolling=%.17g upstream=%.17g diff=%.9g\\n",
                name, tracker->energy(), scan,
                std::fabs(tracker->energy() - scan));
    return false;
  }
  return true;
}

int main() {
  bool ok = true;
  RollingDelayEnergy tracker(257u);
  stmlib::DelayLine<float, 257u> upstream;
  upstream.Init();
  ok &= CheckTracker("initial", &tracker, 1e-15, 1e-12);
  ok &= CheckUpstream("upstream initial", &tracker, &upstream);

  for (size_t i = 0; i < 257u; ++i) {
    const float x = (i & 1u) ? 0.75f : -0.5f;
    tracker.Write(x);
    upstream.Write(x);
  }
  ok &= CheckTracker("filled", &tracker, 1e-12, 1e-12);
  ok &= CheckUpstream("upstream filled", &tracker, &upstream);

  // Repeated circular wraparound and mixed-amplitude tails.
  uint32_t rng = 0x52494331u;
  for (uint32_t i = 0; i < 2000000u; ++i) {
    rng = rng * 1664525u + 1013904223u;
    float x = (static_cast<float>(rng >> 8) / 16777216.0f) * 2.0f - 1.0f;
    if ((i % 997u) < 800u) x *= 1e-4f;
    else x *= 0.9f;
    tracker.Write(x);
    upstream.Write(x);
    if ((i % 4093u) == 0u) {
      ok &= CheckTracker("wrap/drift", &tracker, 1e-10, 2e-10);
      ok &= CheckUpstream("upstream wrap/drift", &tracker, &upstream);
    }
  }
  ok &= CheckTracker("final drift", &tracker, 1e-10, 2e-10);
  ok &= CheckUpstream("upstream final drift", &tracker, &upstream);

  tracker.Reset();
  upstream.Reset();
  ok &= CheckTracker("reset", &tracker, 1e-15, 1e-12);
  ok &= CheckUpstream("upstream reset", &tracker, &upstream);
  if (tracker.write_ptr() != 0u) {
    std::puts("FAIL: reset did not restore tracker pointer");
    ok = false;
  }

  for (size_t i = 0; i < tracker.size() * 3u; ++i) {
    const float x = i < tracker.size() ? 0.25f : 0.0f;
    tracker.Write(x);
    upstream.Write(x);
    if ((i % 31u) == 0u) {
      ok &= CheckTracker("post-reset refill", &tracker, 1e-12, 1e-12);
      ok &= CheckUpstream("upstream post-reset refill", &tracker, &upstream);
    }
  }
  ok &= CheckTracker("post-reset drained", &tracker, 1e-12, 1e-12);
  ok &= CheckUpstream("upstream post-reset drained", &tracker, &upstream);

  // Exercise the upstream compound write paths. ReadHermite is read-only;
  // WriteRead writes its input; Allpass writes input + coefficient * delayed.
  uint32_t op_rng = 0xA17E5u;
  for (uint32_t i = 0; i < 200000u; ++i) {
    op_rng = op_rng * 1664525u + 1013904223u;
    const float input = (static_cast<float>(op_rng >> 8) / 16777216.0f - 0.5f) * 0.08f;
    const size_t delay = 1u + (op_rng % 240u);
    const float hermite_delay = 1.25f + static_cast<float>(op_rng % 230u) * 0.731f;
    const float hermite = upstream.ReadHermite(hermite_delay);
    if (!std::isfinite(hermite)) {
      std::puts("FAIL: upstream Hermite read became non-finite");
      ok = false;
      break;
    }
    if ((i % 3u) == 0u) {
      tracker.Write(input);
      upstream.WriteRead(input, static_cast<float>(delay) + 0.375f);
    } else {
      const float coefficient = (i & 1u) ? 0.37f : -0.61f;
      const float delayed = upstream.Read(delay);
      const float written = input + coefficient * delayed;
      tracker.Write(written);
      const float output = upstream.Allpass(input, delay, coefficient);
      if (!std::isfinite(output)) {
        std::puts("FAIL: upstream allpass output became non-finite");
        ok = false;
        break;
      }
    }
    if ((i % 997u) == 0u) {
      ok &= CheckUpstream("compound WriteRead/Allpass", &tracker, &upstream);
    }
  }
  ok &= CheckUpstream("compound operations final", &tracker, &upstream);

  // The tracker separately defines non-finite sanitization; the real upstream
  // DelayLine stores non-finite samples unchanged, so this parity test is finite-only.
  RollingDelayEnergy finite_policy(3u);
  finite_policy.Write(1.0f);
  finite_policy.Write(std::numeric_limits<float>::quiet_NaN());
  finite_policy.Write(std::numeric_limits<float>::infinity());
  ok &= CheckTracker("non-finite sanitization policy", &finite_policy, 1e-12, 1e-12);

  if (!ok) return 1;
  std::puts("PASS: rolling energy matches pinned stmlib DelayLine full scan across wraparound, long drift run and reset.");
  return 0;
}
