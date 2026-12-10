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

/* Runs the same fixed workload for five models x three polyphony settings.
 * The caller supplies a free-running tick reader; unsigned subtraction handles
 * timer wrap. This API owns an isolated Rings instance and never calls the
 * production Rings/Clouds ABI. */
int32_t ric_rings_bench_run(ric_rings_bench_ticks_fn read_ticks,
                            ric_rings_bench_result_t *results,
                            uint32_t result_capacity);
uint32_t ric_rings_bench_part_bytes(void);

#ifdef __cplusplus
}
#endif
#endif
