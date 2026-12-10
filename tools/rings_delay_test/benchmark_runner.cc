// SPDX-License-Identifier: GPL-3.0-only
// Isolated Rings execution benchmark. Compile only in the diagnostic target.
#include <new>
#include <stdint.h>
#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "rings/dsp/dsp.h"
#include "stmlib/utils/random.h"
#include "rings_benchmark_runner.h"

namespace {
const uint32_t kWarmupBlocks = 8u;
const uint32_t kMeasuredBlocks = 64u;
const uint32_t kBaseSeed = 0x52494331u;

__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_bench_part_storage[sizeof(rings::Part)];
__attribute__((used, section(".pool"), aligned(16)))
float ric_bench_input[rings::kMaxBlockSize];
__attribute__((used, section(".pool"), aligned(16)))
float ric_bench_out[rings::kMaxBlockSize];
__attribute__((used, section(".pool"), aligned(16)))
float ric_bench_aux[rings::kMaxBlockSize];

rings::Part *part;
rings::Patch patch;
rings::PerformanceState state;
uint8_t constructed;
#if defined(RIC_BENCH_HOST_TEST)
__attribute__((used, section(".pool"), aligned(16)))
uint16_t ric_bench_host_reverb[32768];
#endif

void PrepareInput() {
  for (uint32_t i = 0; i < rings::kMaxBlockSize; ++i) {
    const int32_t raw = static_cast<int32_t>((i * 37u + 19u) % 511u) - 255;
    ric_bench_input[i] = static_cast<float>(raw) * (1.0f / 4096.0f);
  }
}

void Configure(uint32_t model, uint32_t polyphony) {
#if !defined(RIC_BENCH_HOST_TEST)
  part->Init();
#else
  part->Init(ric_bench_host_reverb);
#endif
  part->set_model(static_cast<rings::ResonatorModel>(model));
  part->set_polyphony(static_cast<int32_t>(polyphony));
  patch.structure = 0.43f;
  patch.brightness = 0.61f;
  patch.damping = 0.72f;
  patch.position = 0.28f;
  state.strum = false;
  state.internal_exciter = true;
  state.internal_strum = true;
  state.internal_note = true;
  state.tonic = 0.0f;
  state.note = 48.0f;
  state.fm = 0.0f;
  state.chord = 4;
}

bool OutputsFinite(float *checksum) {
  float sum = 0.0f;
  for (uint32_t i = 0; i < rings::kMaxBlockSize; ++i) {
    const float left = ric_bench_out[i];
    const float right = ric_bench_aux[i];
    if (left != left || right != right || left > 1000000.0f ||
        left < -1000000.0f || right > 1000000.0f || right < -1000000.0f) {
      return false;
    }
    sum += left * 0.5f + right * 0.25f;
  }
  *checksum = sum;
  return true;
}
}  // namespace

extern "C" int32_t ric_rings_bench_run(ric_rings_bench_ticks_fn read_ticks,
                                       ric_rings_bench_result_t *results,
                                       uint32_t result_capacity) {
  if (!read_ticks || !results || result_capacity < RIC_RINGS_BENCH_CASES) {
    return -1;
  }
  if (!constructed) {
    part = new (ric_bench_part_storage) rings::Part();
#if defined(RIC_BENCH_HOST_TEST)
    part->Init(ric_bench_host_reverb);
#endif
    constructed = 1u;
  }
  PrepareInput();

  uint32_t result_index = 0u;
  for (uint32_t model = 0u; model < 5u; ++model) {
    for (uint32_t poly_index = 0u; poly_index < 3u; ++poly_index) {
      const uint32_t polyphony = poly_index == 0u ? 1u :
                                 poly_index == 1u ? 2u : 4u;
      Configure(model, polyphony);

      stmlib::Random::Seed(kBaseSeed + model * 17u + polyphony);
      for (uint32_t block = 0u; block < kWarmupBlocks; ++block) {
        state.strum = (block & 7u) == 0u;
        state.note = 48.0f + static_cast<float>(block % 24u) * 0.25f;
        part->Process(state, patch, ric_bench_input,
                      ric_bench_out, ric_bench_aux, rings::kMaxBlockSize);
      }

      stmlib::Random::Seed(kBaseSeed + model * 17u + polyphony);
      const uint32_t start = read_ticks();
      for (uint32_t block = 0u; block < kMeasuredBlocks; ++block) {
        state.strum = (block & 7u) == 0u;
        state.note = 48.0f + static_cast<float>(block % 24u) * 0.25f;
        part->Process(state, patch, ric_bench_input,
                      ric_bench_out, ric_bench_aux, rings::kMaxBlockSize);
      }
      const uint32_t elapsed = read_ticks() - start;

      results[result_index].model = model;
      results[result_index].polyphony = polyphony;
      results[result_index].elapsed_ticks = elapsed;
      results[result_index].valid = OutputsFinite(&results[result_index].checksum) ? 1u : 0u;
      if (!results[result_index].valid) {
        return -2;
      }
      ++result_index;
    }
  }
  return static_cast<int32_t>(result_index);
}

extern "C" uint32_t ric_rings_bench_part_bytes(void) {
  return static_cast<uint32_t>(sizeof(rings::Part));
}
