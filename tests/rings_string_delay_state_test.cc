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

  double tail_output_energy = 0.0;
  double tail_output_peak = 0.0;
  size_t tail_output_samples = 0;
  for (size_t block = 0; block < 8; ++block) {
    for (size_t i = 0; i < 64; ++i) {
      in[i] = 0.0f;
      out[i] = 0.0f;
      aux[i] = 0.0f;
    }
    string.Process(in, out, aux, 64);
    for (size_t i = 0; i < 64; ++i) {
      const double main_sample = static_cast<double>(out[i]);
      const double aux_sample = static_cast<double>(aux[i]);
      tail_output_energy += main_sample * main_sample + aux_sample * aux_sample;
      const double main_magnitude = std::fabs(main_sample);
      const double aux_magnitude = std::fabs(aux_sample);
      if (main_magnitude > tail_output_peak) tail_output_peak = main_magnitude;
      if (aux_magnitude > tail_output_peak) tail_output_peak = aux_magnitude;
      tail_output_samples += 2;
    }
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
  const double tail_output_rms = tail_output_samples
      ? std::sqrt(tail_output_energy / static_cast<double>(tail_output_samples))
      : 0.0;
  if (!std::isfinite(tail_output_energy) || !std::isfinite(tail_output_rms) ||
      !std::isfinite(tail_output_peak) || !(tail_output_energy > 0.0) ||
      !(tail_output_peak > 0.0)) {
    std::fprintf(stderr,
        "FAIL: String stored delay energy did not produce a measurable zero-input output tail\\n");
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
  const double fir_before_init = string.HostDampingFirHistorySumSquares();
  const double iir_before_init = string.HostIirDampingStateSumSquares();
  const double dc_before_init = string.HostDispersionDcBlockerStateSumSquares();
  if (!(fir_before_init > 0.0) || !(iir_before_init > 0.0) ||
      !(dc_before_init > 0.0) || !std::isfinite(fir_before_init) ||
      !std::isfinite(iir_before_init) || !std::isfinite(dc_before_init)) {
    std::fprintf(stderr, "FAIL: expected FIR/IIR/DC-blocker state was not excited\\n");
    return 1;
  }

  // Establish a known phase in the normal-pitch path, then enter the
  // sub-11.7 Hz resampling path and inspect the phase across Init().
  for (size_t i = 0; i < 64; ++i) in[i] = out[i] = aux[i] = 0.0f;
  string.set_frequency(220.0f / 48000.0f);
  string.Process(in, out, aux, 64);
  string.set_frequency(0.0001f);
  string.Process(in, out, aux, 64);
  const float low_frequency_phase = string.HostSrcPhase();
  if (!(low_frequency_phase >= 0.0f && low_frequency_phase < 1.0f))
    { std::fprintf(stderr, "FAIL: low-frequency source phase is out of range\\n"); return 1; }

  string.Init(true);
  const double fir_after_init = string.HostDampingFirHistorySumSquares();
  const double iir_after_init = string.HostIirDampingStateSumSquares();
  const double dc_after_init = string.HostDispersionDcBlockerStateSumSquares();
  const float phase_after_init = string.HostSrcPhase();
  if (fir_after_init != 0.0 || iir_after_init != 0.0 || dc_after_init != 0.0) {
    std::fprintf(stderr, "FAIL: String Init did not clear FIR/IIR/DC-blocker dynamic state\\n");
    return 1;
  }
  if (phase_after_init != low_frequency_phase) {
    std::fprintf(stderr, "FAIL: String Init unexpectedly changed low-frequency src_phase_\\n");
    return 1;
  }
  std::printf("PASS: String zero-input tail %lu output samples RMS=%.9g peak=%.9g energy=%.9g; stored main delay=%.9g stiffness delay=%.9g; internal state %.9g -> %.9g after parameter changes\\n",
      static_cast<unsigned long>(tail_output_samples), tail_output_rms,
      tail_output_peak, tail_output_energy, main_energy, stiffness_energy,
      internal_before, internal_after);
  return 0;
}
