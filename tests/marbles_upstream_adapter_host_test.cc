/* SPDX-License-Identifier: GPL-3.0-only
 * Runtime host test for the actual pinned upstream Marbles generators.
 */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "firmware/cxx/marbles_upstream_adapter.h"
#include "marbles/random/random_generator.h"

namespace {

const size_t kBlock = 128;
const float kSampleRate = 48000.0f;

void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\\n", message);
    std::exit(1);
  }
}

struct Fixture {
  marbles::RandomGenerator fallback;
  marbles::RandomStream stream;
  ric::MarblesUpstreamAdapter adapter;

  explicit Fixture(uint32_t seed) {
    fallback.Init(seed);
    stream.Init(&fallback);
    Require(adapter.Init(&stream, kSampleRate), "adapter initialization rejected");
  }
};

ric::MarblesUpstreamControls Controls() {
  ric::MarblesUpstreamControls c = {};
  c.t_model = marbles::T_GENERATOR_MODEL_COMPLEMENTARY_BERNOULLI;
  c.t_range = marbles::T_GENERATOR_RANGE_1X;
  c.t_rate = 0.0f;
  c.t_bias = 0.5f;
  c.t_jitter = 0.0f;
  c.t_deja_vu = 0.0f;
  c.t_length = 16;
  c.t_pulse_width_mean = 0.5f;
  c.t_pulse_width_std = 0.0f;
  c.t_use_external_clock = false;
  c.xy_clock_source = marbles::CLOCK_SOURCE_INTERNAL_T1_T2_T3;
  c.x_settings.control_mode = marbles::CONTROL_MODE_IDENTICAL;
  c.x_settings.voltage_range = marbles::VOLTAGE_RANGE_FULL;
  c.x_settings.register_mode = false;
  c.x_settings.register_value = 0.0f;
  c.x_settings.spread = 0.5f;
  c.x_settings.bias = 0.5f;
  c.x_settings.steps = 0.5f;
  c.x_settings.deja_vu = 0.0f;
  c.x_settings.scale_index = 0;
  c.x_settings.length = 16;
  c.x_settings.ratio.p = 1;
  c.x_settings.ratio.q = 1;
  c.y_settings = c.x_settings;
  return c;
}

void FillRamps(float* external, float* master, float* slave0,
               float* slave1, size_t count, size_t frame) {
  for (size_t i = 0; i < count; ++i) {
    const float phase = static_cast<float>((frame + i) % 64) / 64.0f;
    external[i] = phase;
    master[i] = phase;
    slave0[i] = phase;
    slave1[i] = phase;
  }
}

void TestActualGeneratorsRunAndStayFinite() {
  Fixture fixture(0x52494331u);
  ric::MarblesUpstreamControls controls = Controls();
  float external[kBlock], master[kBlock], slave0[kBlock], slave1[kBlock];
  bool gates[kBlock * 2] = {};
  float xy[kBlock * 4] = {};
  marbles::Ramps ramps = {external, master, {slave0, slave1}};
  ric::MarblesUpstreamOutputs outputs = {gates, xy};
  bool reset = true;
  for (size_t block = 0; block < 8; ++block) {
    FillRamps(external, master, slave0, slave1, kBlock, block * kBlock);
    Require(fixture.adapter.Process(controls, &reset, NULL, ramps, kBlock, outputs),
            "valid upstream generator block rejected");
    reset = false;
    for (size_t i = 0; i < kBlock * 4; ++i) {
      Require(std::isfinite(xy[i]), "XY generator emitted non-finite output");
      Require(xy[i] >= -1.001f && xy[i] <= 1.001f,
              "XY generator output outside normalized bounds");
    }
  }
}

void TestRejectedOversizeDoesNotAdvanceState() {
  Fixture tested(0x13572468u);
  Fixture reference(0x13572468u);
  ric::MarblesUpstreamControls controls = Controls();
  float external[kBlock], master[kBlock], slave0[kBlock], slave1[kBlock];
  bool tested_gates[kBlock * 2] = {};
  bool reference_gates[kBlock * 2] = {};
  float tested_xy[kBlock * 4] = {};
  float reference_xy[kBlock * 4] = {};
  marbles::Ramps ramps = {external, master, {slave0, slave1}};
  FillRamps(external, master, slave0, slave1, kBlock, 0);
  bool reset_a = true;
  bool reset_b = true;
  bool oversized_gates[ric::kMarblesUpstreamMaxBlockSamples * 2 + 2] = {};
  float oversized_xy[ric::kMarblesUpstreamMaxBlockSamples * 4 + 4] = {};
  ric::MarblesUpstreamOutputs oversized = {oversized_gates, oversized_xy};
  Require(!tested.adapter.Process(controls, &reset_a, NULL, ramps,
                                  ric::kMarblesUpstreamMaxBlockSamples + 1,
                                  oversized),
          "oversized block was not rejected");
  ric::MarblesUpstreamOutputs a = {tested_gates, tested_xy};
  ric::MarblesUpstreamOutputs b = {reference_gates, reference_xy};
  Require(tested.adapter.Process(controls, &reset_a, NULL, ramps, kBlock, a),
          "tested adapter rejected valid block after oversized request");
  Require(reference.adapter.Process(controls, &reset_b, NULL, ramps, kBlock, b),
          "reference adapter rejected valid block");
  Require(std::memcmp(tested_gates, reference_gates, sizeof(tested_gates)) == 0,
          "rejected oversized request advanced T generator state");
  Require(std::memcmp(tested_xy, reference_xy, sizeof(tested_xy)) == 0,
          "rejected oversized request advanced XY generator state");
}


void TestBlockSplitEquivalence() {
  Fixture whole(0x24681357u);
  Fixture split(0x24681357u);
  const size_t total = kBlock * 2;
  float ext[total], master[total], slave0[total], slave1[total];
  bool whole_gates[total * 2] = {};
  bool split_gates[total * 2] = {};
  float whole_xy[total * 4] = {};
  float split_xy[total * 4] = {};
  FillRamps(ext, master, slave0, slave1, total, 0);
  ric::MarblesUpstreamControls controls = Controls();
  bool whole_reset = true;
  marbles::Ramps whole_ramps = {ext, master, {slave0, slave1}};
  ric::MarblesUpstreamOutputs whole_outputs = {whole_gates, whole_xy};
  Require(whole.adapter.Process(controls, &whole_reset, NULL, whole_ramps,
                               total, whole_outputs),
          "whole-block adapter call rejected");

  bool split_reset = true;
  for (size_t block = 0; block < 2; ++block) {
    const size_t offset = block * kBlock;
    marbles::Ramps ramps = {ext + offset, master + offset,
                            {slave0 + offset, slave1 + offset}};
    ric::MarblesUpstreamOutputs outputs = {
        split_gates + offset * 2, split_xy + offset * 4};
    Require(split.adapter.Process(controls, &split_reset, NULL, ramps,
                                  kBlock, outputs),
            "split-block adapter call rejected");
    split_reset = false;
  }
  Require(std::memcmp(whole_gates, split_gates, sizeof(whole_gates)) == 0,
          "T output differs between whole and split blocks");
  Require(std::memcmp(whole_xy, split_xy, sizeof(whole_xy)) == 0,
          "XY output differs between whole and split blocks");
}


void TestExternalClockRequirementsAreIndependent() {
  Fixture fixture(0x10293847u);
  ric::MarblesUpstreamControls controls = Controls();
  float external[kBlock], master[kBlock], slave0[kBlock], slave1[kBlock];
  bool gates[kBlock * 2] = {};
  float xy[kBlock * 4] = {};
  FillRamps(external, master, slave0, slave1, kBlock, 0);
  marbles::Ramps ramps = {external, master, {slave0, slave1}};
  ric::MarblesUpstreamOutputs outputs = {gates, xy};
  bool reset = true;

  controls.t_use_external_clock = true;
  controls.xy_clock_source = marbles::CLOCK_SOURCE_INTERNAL_T1_T2_T3;
  Require(!fixture.adapter.Process(controls, &reset, NULL, ramps, kBlock, outputs),
          "T external clock accepted without external gate flags");

  controls.t_use_external_clock = false;
  controls.xy_clock_source = marbles::CLOCK_SOURCE_EXTERNAL;
  Require(!fixture.adapter.Process(controls, &reset, NULL, ramps, kBlock, outputs),
          "XY external clock accepted without external gate flags");

  controls.xy_clock_source = marbles::CLOCK_SOURCE_INTERNAL_T1_T2_T3;
  Require(fixture.adapter.Process(controls, &reset, NULL, ramps, kBlock, outputs),
          "internal T and XY clocks rejected after external validation checks");
}

}  // namespace

int main() {
  TestActualGeneratorsRunAndStayFinite();
  TestRejectedOversizeDoesNotAdvanceState();
  TestBlockSplitEquivalence();
  TestExternalClockRequirementsAreIndependent();
  std::puts("PASS: pinned upstream Marbles T/XY runtime adapter host tests");
  return 0;
}
