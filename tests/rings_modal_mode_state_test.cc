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
  bool residual_mode_state = false;
  double max_mode_energy = 0.0;
  double final_mode_energy = 0.0;
  double max_mode_abs = 0.0;
  for (size_t block = 0; block < 256; ++block) {
    for (size_t i = 0; i < 64; ++i) {
      in[i] = 0.0f;
      out[i] = 0.0f;
      aux[i] = 0.0f;
    }
    resonator.Process(in, out, aux, 64);
    const double energy = resonator.HostModeStateSumSquares();
    const double mode_max = resonator.HostModeStateMaxAbs();
    if (!std::isfinite(energy) || !std::isfinite(mode_max)) finite_state = false;
    if (energy > 1.0e-12 && mode_max > 1.0e-7) residual_mode_state = true;
    if (energy > max_mode_energy) max_mode_energy = energy;
    final_mode_energy = energy;
    if (mode_max > max_mode_abs) max_mode_abs = mode_max;
  }

  if (!finite_state || !residual_mode_state || final_mode_energy <= 1.0e-12) {
    std::fprintf(stderr,
        "FAIL: Modal per-mode state did not persist through zero-input rendering (max energy %.9g, final energy %.9g, max abs %.9g)\n",
        max_mode_energy, final_mode_energy, max_mode_abs);
    return 1;
  }
  std::printf(
      "PASS: Modal per-mode SVF state persisted through 256 zero-input blocks (max energy %.9g, final energy %.9g, max abs %.9g)\n",
      max_mode_energy, final_mode_energy, max_mode_abs);
  return 0;
}
