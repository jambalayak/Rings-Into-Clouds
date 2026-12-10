// SPDX-License-Identifier: GPL-3.0-only
// Host execution tests for the isolated Rings benchmark runner.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "rings_benchmark_runner.h"

namespace {
void Require(bool condition, const char* message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

uint32_t ticks;
uint32_t TickStep() {
  ticks += 100u;
  return ticks;
}

void TestArgumentValidation() {
  ric_rings_bench_result_t results[RIC_RINGS_BENCH_CASES];
  std::memset(results, 0x5a, sizeof(results));
  Require(ric_rings_bench_run(NULL, results, RIC_RINGS_BENCH_CASES) == -1,
          "null tick reader must be rejected");
  Require(ric_rings_bench_run(TickStep, NULL, RIC_RINGS_BENCH_CASES) == -1,
          "null results must be rejected");
  Require(ric_rings_bench_run(TickStep, results, RIC_RINGS_BENCH_CASES - 1) == -1,
          "undersized result array must be rejected");
}

void TestCompleteWorkload() {
  ric_rings_bench_result_t first[RIC_RINGS_BENCH_CASES];
  ric_rings_bench_result_t second[RIC_RINGS_BENCH_CASES];
  ticks = 0xfffffff0u;  // Deliberately cross uint32_t timer wrap.
  const int32_t count = ric_rings_bench_run(
      TickStep, first, RIC_RINGS_BENCH_CASES);
  Require(count == static_cast<int32_t>(RIC_RINGS_BENCH_CASES),
          "runner must return all 15 model/polyphony cases");

  const uint32_t models[] = {0u, 1u, 2u, 3u, 4u};
  const uint32_t voices[] = {1u, 2u, 4u};
  for (uint32_t model = 0; model < 5u; ++model) {
    for (uint32_t poly = 0; poly < 3u; ++poly) {
      const uint32_t i = model * 3u + poly;
      Require(first[i].model == models[model], "model ordering mismatch");
      Require(first[i].polyphony == voices[poly], "polyphony ordering mismatch");
      Require(first[i].elapsed_ticks == 100u,
              "unsigned timer delta must survive wrap and report one tick step");
      Require(first[i].valid == 1u, "runner marked finite output invalid");
      Require(std::isfinite(first[i].checksum), "checksum is non-finite");
    }
  }

  const int32_t second_count = ric_rings_bench_run(
      TickStep, second, RIC_RINGS_BENCH_CASES);
  Require(second_count == count, "second run case count changed");
  for (uint32_t i = 0; i < RIC_RINGS_BENCH_CASES; ++i) {
    Require(second[i].model == first[i].model, "repeat model changed");
    Require(second[i].polyphony == first[i].polyphony, "repeat polyphony changed");
    Require(second[i].valid == 1u, "repeat output invalid");
    Require(std::fabs(second[i].checksum - first[i].checksum) < 1.0e-6f,
            "fixed seed/workload checksum is not deterministic");
  }
  Require(ric_rings_bench_part_bytes() > 0u,
          "runner Part storage size must be reported");
}

}  // namespace

int main() {
  TestArgumentValidation();
  TestCompleteWorkload();
  std::puts("PASS: isolated Rings benchmark runner host execution tests");
  return 0;
}
