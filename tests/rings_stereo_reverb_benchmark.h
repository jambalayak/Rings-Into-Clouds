/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef RIC_STEREO_REVERB_BENCHMARK_H
#define RIC_STEREO_REVERB_BENCHMARK_H
#include <stdint.h>
typedef uint32_t (*ric_reverb_bench_ticks_fn)(void);
typedef struct {
    uint32_t mode, frames, blocks, total_ticks;
    uint32_t min_ticks, p95_ticks, max_ticks, valid;
} ric_reverb_bench_result_t;
int32_t ric_reverb_bench_start(ric_reverb_bench_result_t *out, uint32_t capacity);
int32_t ric_reverb_bench_step(ric_reverb_bench_ticks_fn ticks, uint32_t max_blocks);
#endif
