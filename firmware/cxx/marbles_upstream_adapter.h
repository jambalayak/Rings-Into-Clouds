/* SPDX-License-Identifier: GPL-3.0-only
 * FM-1 fixed-capacity wrapper for the pinned upstream Marbles generators.
 *
 * The caller owns clock/ramp generation and RandomStream initialization.
 * This wrapper does not call Rings or attach itself to the audio path.
 */
#ifndef RIC_MARBLES_UPSTREAM_ADAPTER_H
#define RIC_MARBLES_UPSTREAM_ADAPTER_H

#include <stddef.h>
#include <stdint.h>

#include "marbles/random/random_stream.h"
#include "marbles/random/t_generator.h"
#include "marbles/random/x_y_generator.h"

namespace ric {

static const size_t kMarblesUpstreamMaxBlockSamples = 256;

struct MarblesUpstreamControls {
  marbles::TGeneratorModel t_model;
  marbles::TGeneratorRange t_range;
  float t_rate;
  float t_bias;
  float t_jitter;
  float t_deja_vu;
  int t_length;
  float t_pulse_width_mean;
  float t_pulse_width_std;
  bool t_use_external_clock;
  marbles::ClockSource xy_clock_source;
  marbles::GroupSettings x_settings;
  marbles::GroupSettings y_settings;
};

/* Caller-provided buffers use upstream's interleaved sample-major layout:
 * gates[2 * sample + 0] is T1 and gates[2 * sample + 1] is T2;
 * xy[4 * sample + 0..3] is X1, X2, X3 and Y respectively. */
struct MarblesUpstreamOutputs {
  bool* gates;
  float* xy;
};

class MarblesUpstreamAdapter {
 public:
  MarblesUpstreamAdapter() : initialized_(false) {}

  bool Init(marbles::RandomStream* random_stream, float sample_rate) {
    if (!random_stream || !(sample_rate > 0.0f)) {
      initialized_ = false;
      return false;
    }
    t_generator_.Init(random_stream, sample_rate);
    xy_generator_.Init(random_stream, sample_rate);
    initialized_ = true;
    return true;
  }

  /* All input ramp arrays and output arrays must contain block_samples
   * elements per channel. A rejected call does not advance either generator.
   * reset is a one-block edge owned by the caller; this method does not
   * retain or manufacture transport state. */
  bool Process(const MarblesUpstreamControls& controls,
               bool* reset,
               const stmlib::GateFlags* external_clock,
               const marbles::Ramps& ramps,
               size_t block_samples,
               MarblesUpstreamOutputs outputs) {
    if (!initialized_ || !reset ||
        ((controls.t_use_external_clock ||
          controls.xy_clock_source == marbles::CLOCK_SOURCE_EXTERNAL) &&
         !external_clock) ||
        !ramps.external || !ramps.master ||
        !ramps.slave[0] || !ramps.slave[1] ||
        !outputs.gates || !outputs.xy ||
        !block_samples || block_samples > kMarblesUpstreamMaxBlockSamples) {
      return false;
    }

    t_generator_.set_model(controls.t_model);
    t_generator_.set_range(controls.t_range);
    t_generator_.set_rate(controls.t_rate);
    t_generator_.set_bias(controls.t_bias);
    t_generator_.set_jitter(controls.t_jitter);
    t_generator_.set_deja_vu(controls.t_deja_vu);
    t_generator_.set_length(controls.t_length);
    t_generator_.set_pulse_width_mean(controls.t_pulse_width_mean);
    t_generator_.set_pulse_width_std(controls.t_pulse_width_std);

    /* Both generators must observe the same reset edge. T's ramp extractor
     * may consume its private copy while processing external clock input. */
    bool t_reset = *reset;
    bool xy_reset = *reset;
    t_generator_.Process(
        controls.t_use_external_clock,
        &t_reset, external_clock, ramps, outputs.gates, block_samples);

    /* Upstream writes both gate and XY buffers sample-major/interleaved. */
    xy_generator_.Process(
        controls.xy_clock_source,
        controls.x_settings,
        controls.y_settings,
        &xy_reset,
        external_clock,
        ramps,
        outputs.xy,
        block_samples);
    return true;
  }

  bool initialized() const { return initialized_; }

 private:
  marbles::TGenerator t_generator_;
  marbles::XYGenerator xy_generator_;
  bool initialized_;
};

}  // namespace ric

#endif  // RIC_MARBLES_UPSTREAM_ADAPTER_H
