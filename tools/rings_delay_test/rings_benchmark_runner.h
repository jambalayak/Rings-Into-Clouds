// SPDX-License-Identifier: GPL-3.0-only
// Test-only Rings benchmark API. Not part of the production firmware interface.
#ifndef RIC_RINGS_BENCHMARK_RUNNER_H_
#define RIC_RINGS_BENCHMARK_RUNNER_H_
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define RIC_RINGS_BENCH_CASES 15u

typedef uint32_t (*ric_rings_bench_ticks_fn)(void);

typedef struct {
  uint32_t model;
  uint32_t polyphony;
  uint32_t elapsed_ticks;
  float checksum;
  uint32_t valid;
} ric_rings_bench_result_t;

/* Start owns an isolated Rings Part and retains the caller's results buffer
 * until completion. step processes at most max_blocks per call, allowing a UI
 * diagnostic to make progress without blocking a whole screen frame.
 * Returns 0 while running, 1 when complete, and a negative value on error. */
int32_t ric_rings_bench_start(ric_rings_bench_result_t *results,
                              uint32_t result_capacity);
int32_t ric_rings_bench_step(ric_rings_bench_ticks_fn read_ticks,
                             uint32_t max_blocks);
uint32_t ric_rings_bench_part_bytes(void);
uint32_t ric_rings_bench_cases_completed(void);

#ifdef __cplusplus
}
#endif
#endif
