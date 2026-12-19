#include <algorithm>
#include <cmath>
#include <cstdio>
#include "rings/dsp/fm_voice.h"

struct Result {
  double peak;
  double late_rms;
  double late_peak;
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

  const size_t kBlocks = 16384;
  const size_t kLateBlocks = 1024;
  double peak = 0.0;
  double late_energy = 0.0;
  double late_peak = 0.0;
  size_t late_samples = 0;
  for (size_t block = 0; block < kBlocks; ++block) {
    std::fill(in, in + 64, 0.0f);
    std::fill(out, out + 64, 0.0f);
    std::fill(aux, aux + 64, 0.0f);
    voice.Process(in, out, aux, 64);
    for (size_t i = 0; i < 64; ++i) {
      const double sample = std::max(
          std::fabs(static_cast<double>(out[i])),
          std::fabs(static_cast<double>(aux[i])));
      peak = std::max(peak, sample);
      if (block >= kBlocks - kLateBlocks) {
        late_energy += sample * sample;
        late_peak = std::max(late_peak, sample);
        ++late_samples;
      }
    }
  }
  return {peak, std::sqrt(late_energy / late_samples), late_peak,
          voice.HostStateSumSquares(), voice.HostAmplitudeEnvelope(),
          voice.HostBrightnessEnvelope(), voice.HostGain(),
          voice.HostPreviousSample()};
}

struct FirstBlockResults {
  double retained_difference;
  double cleared_difference;
};

static FirstBlockResults FirstBlockDifference(float feedback,
                                               float retained_sample) {
  rings::FMVoice retained;
  rings::FMVoice cleared;
  rings::FMVoice baseline;
  retained.Init();
  cleared.Init();
  baseline.Init();
  retained.HostSetPreviousSample(retained_sample);
  cleared.HostSetPreviousSample(retained_sample);
  baseline.HostSetPreviousSample(retained_sample);
  retained.Init();
  cleared.Init();
  baseline.Init();
  // Simulate the proposed explicit reset in the generated host copy only.
  cleared.HostSetPreviousSample(0.0f);
  baseline.HostSetPreviousSample(0.0f);
  rings::FMVoice* voices[] = {&retained, &cleared, &baseline};
  for (size_t i = 0; i < 3; ++i) {
    rings::FMVoice* voice = voices[i];
    voice->set_frequency(220.0f / rings::kSampleRate);
    voice->set_ratio(0.5f);
    voice->set_brightness(0.92f);
    voice->set_damping(0.30f);
    voice->set_position(0.5f);
    voice->set_feedback_amount(feedback);
    voice->TriggerInternalEnvelope();
  }
  if (retained.HostPreviousSample() != retained_sample ||
      cleared.HostPreviousSample() != 0.0f ||
      baseline.HostPreviousSample() != 0.0f) {
    std::fprintf(stderr, "FAIL: FMVoice retained/cleared previous_sample fixture mismatch\\n");
    return {-1.0, -1.0};
  }
  float in[64] = {};
  float out[3][64] = {};
  float aux[3][64] = {};
  for (size_t v = 0; v < 3; ++v) {
    voices[v]->Process(in, out[v], aux[v], 64);
  }
  double retained_difference = 0.0;
  double cleared_difference = 0.0;
  for (size_t i = 0; i < 64; ++i) {
    retained_difference = std::max(retained_difference,
        std::fabs(static_cast<double>(out[0][i] - out[2][i])));
    retained_difference = std::max(retained_difference,
        std::fabs(static_cast<double>(aux[0][i] - aux[2][i])));
    cleared_difference = std::max(cleared_difference,
        std::fabs(static_cast<double>(out[1][i] - out[2][i])));
    cleared_difference = std::max(cleared_difference,
        std::fabs(static_cast<double>(aux[1][i] - aux[2][i])));
  }
  return {retained_difference, cleared_difference};
}

int main() {
  const Result below = Run(0.30f);
  const Result boundary = Run(0.90f);
  const Result above = Run(0.95f);
  const Result* results[] = {&below, &boundary, &above};
  const FirstBlockResults feedback = FirstBlockDifference(0.95f, 0.75f);
  const FirstBlockResults neutral = FirstBlockDifference(0.5f, 0.75f);
  if (feedback.retained_difference < 0.0 ||
      feedback.cleared_difference < 0.0 ||
      neutral.retained_difference < 0.0 ||
      neutral.cleared_difference < 0.0 ||
      !(feedback.retained_difference > feedback.cleared_difference) ||
      !(feedback.cleared_difference == 0.0) ||
      !(neutral.retained_difference == 0.0) ||
      !(neutral.cleared_difference == 0.0)) {
    std::fprintf(stderr,
        "FAIL: expected retained-sample effect and explicit-clear control: positive feedback retained/cleared %.9g/%.9g, neutral %.9g/%.9g\\n",
        feedback.retained_difference, feedback.cleared_difference,
        neutral.retained_difference, neutral.cleared_difference);
    return 1;
  }
  for (size_t i = 0; i < 3; ++i) {
    const Result& r = *results[i];
    if (!std::isfinite(r.peak) || !std::isfinite(r.late_rms) ||
        !std::isfinite(r.late_peak) || !std::isfinite(r.state) ||
        !std::isfinite(r.amplitude) || !std::isfinite(r.brightness) ||
        !std::isfinite(r.gain) || !std::isfinite(r.previous_sample)) {
      std::fprintf(stderr, "FAIL: non-finite FMVoice result for damping case %zu\\n", i);
      return 1;
    }
  }
  if (!(below.gain < boundary.gain) ||
      !(boundary.gain < above.gain) ||
      !(below.late_rms < above.late_rms)) {
    std::fprintf(stderr,
        "FAIL: expected damping-dependent decay distinction absent: gain %.9g/%.9g/%.9g, late RMS %.9g/%.9g/%.9g\\n",
        below.gain, boundary.gain, above.gain,
        below.late_rms, boundary.late_rms, above.late_rms);
    return 1;
  }
  std::printf(
      "PASS: FMVoice 21.8 s zero-input damping sweep (0.30/0.90/0.95): final gain %.7g/%.7g/%.7g, late RMS %.7g/%.7g/%.7g, late peak %.7g/%.7g/%.7g, amplitude envelope %.7g/%.7g/%.7g; previous_sample explicitly seeded\\n",
      below.gain, boundary.gain, above.gain,
      below.late_rms, boundary.late_rms, above.late_rms,
      below.late_peak, boundary.late_peak, above.late_peak,
      below.amplitude, boundary.amplitude, above.amplitude);
  std::printf(
      "PASS: first-block max OUT/AUX difference after Init (retained/explicitly cleared previous_sample=0.75): positive feedback 0.95 => %.9g/%.9g, neutral feedback 0.50 => %.9g/%.9g\\n",
      feedback.retained_difference, feedback.cleared_difference,
      neutral.retained_difference, neutral.cleared_difference);
  return 0;
}
