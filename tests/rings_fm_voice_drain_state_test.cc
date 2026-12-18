#include <cmath>
#include <cstdio>
#include "rings/dsp/fm_voice.h"

int main() {
  rings::FMVoice voice;
  voice.Init();
  voice.set_frequency(220.0f / rings::kSampleRate);
  voice.set_ratio(0.5f);
  voice.set_brightness(0.92f);
  voice.set_damping(0.42f);
  voice.set_position(0.5f);
  voice.set_feedback_amount(0.95f);
  voice.TriggerInternalEnvelope();

  float in[64] = {};
  float out[64] = {};
  float aux[64] = {};
  in[0] = 1.0f;
  voice.Process(in, out, aux, 64);

  bool finite_state = true;
  double maximum_state = 0.0;
  double final_state = 0.0;
  double max_output_peak = 0.0;
  for (size_t block = 0; block < 256; ++block) {
    for (size_t i = 0; i < 64; ++i) {
      in[i] = 0.0f;
      out[i] = 0.0f;
      aux[i] = 0.0f;
    }
    voice.Process(in, out, aux, 64);
    const double state = voice.HostStateSumSquares();
    if (!std::isfinite(state)) finite_state = false;
    if (state > maximum_state) maximum_state = state;
    final_state = state;
    for (size_t i = 0; i < 64; ++i) {
      const double peak = std::max(std::fabs(static_cast<double>(out[i])),
                                   std::fabs(static_cast<double>(aux[i])));
      if (peak > max_output_peak) max_output_peak = peak;
    }
  }

  if (!finite_state || maximum_state <= 1.0e-10 || final_state <= 1.0e-12) {
    std::fprintf(stderr,
        "FAIL: FMVoice state did not persist through zero-input rendering (max energy %.9g, final energy %.9g, max output %.9g)\n",
        maximum_state, final_state, max_output_peak);
    return 1;
  }
  std::printf(
      "PASS: FMVoice envelope/feedback/follower state persisted through 256 zero-input blocks (max energy %.9g, final energy %.9g, max output %.9g)\n",
      maximum_state, final_state, max_output_peak);
  return 0;
}
