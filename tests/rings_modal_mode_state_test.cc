#include <cmath>
#include <cstdio>
#include "rings/dsp/resonator.h"

int main() {
  rings::Resonator resonator;
  resonator.Init();
  resonator.set_frequency(220.0f / rings::kSampleRate);
  resonator.set_structure(0.18f);
  resonator.set_brightness(0.82f);
  resonator.set_damping(0.42f);
  resonator.set_position(0.37f);

  float in[64] = {};
  float out[64] = {};
  float aux[64] = {};
  in[0] = 1.0f;
  resonator.Process(in, out, aux, 64);

  bool finite_state = true;
  bool individual_mode_state = false;
  bool quiet_sum_with_stored_state = false;
  double max_mode_energy = 0.0;
  double max_sum_peak = 0.0;
  for (size_t block = 0; block < 256; ++block) {
    double peak = 0.0;
    for (size_t i = 0; i < 64; ++i) {
      in[i] = 0.0f;
      out[i] = 0.0f;
      aux[i] = 0.0f;
    }
    resonator.Process(in, out, aux, 64);
    for (size_t i = 0; i < 64; ++i) {
      peak = fmax(peak, fmax(fabs(static_cast<double>(out[i])),
                             fabs(static_cast<double>(aux[i]))));
    }
    const double energy = resonator.HostModeStateSumSquares();
    const double mode_max = resonator.HostModeStateMaxAbs();
    if (!std::isfinite(energy) || !std::isfinite(mode_max)) finite_state = false;
    if (energy > 1.0e-12 && mode_max > 1.0e-7) individual_mode_state = true;
    if (peak > max_sum_peak) max_sum_peak = peak;
    if (energy > 1.0e-8 && peak < 1.0e-4) quiet_sum_with_stored_state = true;
    if (energy > max_mode_energy) max_mode_energy = energy;
  }
  if (!finite_state || !individual_mode_state) {
    std::fprintf(stderr, "FAIL: Modal per-mode state was absent or non-finite\\n");
    return 1;
  }
  if (!quiet_sum_with_stored_state) {
    std::fprintf(stderr,
        "FAIL: no quiet summed-output block with material per-mode state (max energy %.9g, max peak %.9g)\\n",
        max_mode_energy, max_sum_peak);
    return 1;
  }
  std::printf("PASS: Modal summed output became quiet while per-mode SVF state remained (max energy %.9g, max peak %.9g)\\n",
              max_mode_energy, max_sum_peak);
  return 0;
}
