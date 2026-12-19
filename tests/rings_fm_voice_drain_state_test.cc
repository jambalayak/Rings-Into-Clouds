#include <algorithm>
#include <cmath>
#include <cstdio>
#include "rings/dsp/fm_voice.h"

struct Result {
  double peak;
  double state;
  float amplitude;
  float brightness;
  float gain;
  float previous_sample;
};

static Result Run(float damping) {
  rings::FMVoice voice;
  voice.Init();
  // The pinned Init() does not assign previous_sample_. Seed it explicitly
  // through a generated-copy TEST-only seam to make this fixture repeatable.
  voice.HostSetPreviousSample(0.25f);
  voice.set_frequency(220.0f / rings::kSampleRate);
  voice.set_ratio(0.5f);
  voice.set_brightness(0.92f);
  voice.set_damping(damping);
  voice.set_position(0.5f);
  voice.set_feedback_amount(0.95f);
  voice.TriggerInternalEnvelope();

  float in[64] = {};
  float out[64] = {};
  float aux[64] = {};
  in[0] = 1.0f;
  voice.Process(in, out, aux, 64);

  double peak = 0.0;
  for (size_t block = 0; block < 4096; ++block) {
    std::fill(in, in + 64, 0.0f);
    std::fill(out, out + 64, 0.0f);
    std::fill(aux, aux + 64, 0.0f);
    voice.Process(in, out, aux, 64);
    for (size_t i = 0; i < 64; ++i) {
      peak = std::max(peak, std::fabs(static_cast<double>(out[i])));
      peak = std::max(peak, std::fabs(static_cast<double>(aux[i])));
    }
  }
  return {peak, voice.HostStateSumSquares(), voice.HostAmplitudeEnvelope(),
          voice.HostBrightnessEnvelope(), voice.HostGain(),
          voice.HostPreviousSample()};
}

int main() {
  const Result below = Run(0.30f);
  const Result boundary = Run(0.90f);
  const Result above = Run(0.95f);
  const Result* results[] = {&below, &boundary, &above};
  for (size_t i = 0; i < 3; ++i) {
    const Result& r = *results[i];
    if (!std::isfinite(r.peak) || !std::isfinite(r.state) ||
        !std::isfinite(r.amplitude) || !std::isfinite(r.brightness) ||
        !std::isfinite(r.gain) || !std::isfinite(r.previous_sample)) {
      std::fprintf(stderr, "FAIL: non-finite FMVoice result for damping case %zu\n", i);
      return 1;
    }
  }
  if (!(below.gain < above.gain) || !(below.peak < above.peak)) {
    std::fprintf(stderr,
        "FAIL: damping-dependent gain/output distinction absent: below gain %.9g peak %.9g; above gain %.9g peak %.9g\n",
        below.gain, below.peak, above.gain, above.peak);
    return 1;
  }
  std::printf(
      "PASS: FMVoice zero-input damping sweep (0.30/0.90/0.95): gain %.7g/%.7g/%.7g, peak %.7g/%.7g/%.7g, amplitude envelope %.7g/%.7g/%.7g; previous_sample explicitly seeded\n",
      below.gain, boundary.gain, above.gain,
      below.peak, boundary.peak, above.peak,
      below.amplitude, boundary.amplitude, above.amplitude);
  return 0;
}
