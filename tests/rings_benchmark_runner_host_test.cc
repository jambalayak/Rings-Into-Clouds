// SPDX-License-Identifier: GPL-3.0-only
// Host execution tests for the incremental isolated Rings benchmark runner.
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
uint32_t TickStep() { ticks += 100u; return ticks; }

void TestArgumentValidation() {
  ric_rings_bench_result_t results[RIC_RINGS_BENCH_CASES];
  Require(ric_rings_bench_step(TickStep, 1u) == -1,
          "step before start must be rejected");
  Require(ric_rings_bench_start(NULL, RIC_RINGS_BENCH_CASES) == -1,
          "null results must be rejected");
  Require(ric_rings_bench_start(results, RIC_RINGS_BENCH_CASES - 1u) == -1,
          "undersized result array must be rejected");
  Require(ric_rings_bench_start(results, RIC_RINGS_BENCH_CASES) == 0,
          "valid start rejected");
  Require(ric_rings_bench_step(NULL, 1u) == -1,
          "null tick reader must be rejected");
  Require(ric_rings_bench_step(TickStep, 0u) == -1,
          "zero block budget must be rejected");
}

void TestIncrementalWorkload() {
  ric_rings_bench_result_t first[RIC_RINGS_BENCH_CASES];
  ric_rings_bench_result_t second[RIC_RINGS_BENCH_CASES];
  ticks = 0xfffffff0u;
  Require(ric_rings_bench_start(first, RIC_RINGS_BENCH_CASES) == 0,
          "first benchmark start failed");
  uint32_t calls = 0u;
  int32_t status = 0;
  while (status == 0 && calls < 1000u) {
    status = ric_rings_bench_step(TickStep, 8u);
    ++calls;
  }
  Require(status == 1, "incremental run did not complete within bounded steps");
  Require(calls >= 15u, "step API did not spread work across calls");
  Require(ric_rings_bench_step(TickStep, 8u) == 1,
          "completed runner should stay complete");

  const uint32_t voices[] = {1u, 2u, 4u};
  for (uint32_t model = 0; model < 5u; ++model) {
    for (uint32_t poly = 0; poly < 3u; ++poly) {
      const uint32_t i = model * 3u + poly;
      Require(first[i].model == model, "model ordering mismatch");
      Require(first[i].polyphony == voices[poly], "polyphony ordering mismatch");
      Require(first[i].elapsed_ticks == 6400u,
              "per-block timer accumulation or uint32 wrap handling failed");
      Require(first[i].valid == 1u, "runner marked finite output invalid");
      Require(std::isfinite(first[i].checksum), "checksum is non-finite");
    }
  }

  ticks = 0u;
  Require(ric_rings_bench_start(second, RIC_RINGS_BENCH_CASES) == 0,
          "second benchmark start failed");
  calls = 0u;
  status = 0;
  while (status == 0 && calls < 1000u) {
    status = ric_rings_bench_step(TickStep, 8u);
    ++calls;
  }
  Require(status == 1, "second incremental run did not complete");
  for (uint32_t i = 0; i < RIC_RINGS_BENCH_CASES; ++i) {
    Require(second[i].valid == 1u && std::isfinite(second[i].checksum),
            "repeat result is invalid");
  }
  Require(ric_rings_bench_part_bytes() > 0u,
          "runner Part storage size must be reported");
  Require(ric_rings_bench_cases_completed() == RIC_RINGS_BENCH_CASES,
          "completed case counter must reach all 15 cases");
}
}  // namespace

int main() {
  TestArgumentValidation();
  TestIncrementalWorkload();
  std::puts("PASS: incremental isolated Rings benchmark runner host tests");
  return 0;
}
