/* SPDX-License-Identifier: GPL-3.0-only
 * Standalone stereo reverb timing runner. Diagnostic build only. */
#include <stdint.h>
#include "rings_stereo_reverb.h"

#define RIC_REVERB_BENCH_FRAMES 24u
#define RIC_REVERB_BENCH_WARMUP 8u
#define RIC_REVERB_BENCH_BLOCKS 128u
#define RIC_REVERB_BENCH_CASES 3u

typedef uint32_t (*ric_reverb_bench_ticks_fn)(void);
typedef struct {
    uint32_t mode;
    uint32_t frames;
    uint32_t blocks;
    uint32_t total_ticks;
    uint32_t max_ticks;
    uint32_t valid;
} ric_reverb_bench_result_t;

static ric_stereo_reverb_t reverb_state __attribute__((section(".pool"), aligned(16)));
static int16_t input[RIC_REVERB_BENCH_FRAMES * 2u] __attribute__((section(".pool"), aligned(16)));
static int16_t output[RIC_REVERB_BENCH_FRAMES * 2u] __attribute__((section(".pool"), aligned(16)));
static ric_reverb_bench_result_t *results;
static uint32_t case_index, block_index, warmup;
static uint8_t active;

static void configure_case(uint32_t mode)
{
    uint32_t i;
    ric_stereo_reverb_init(&reverb_state);
    for (i = 0; i < RIC_REVERB_BENCH_FRAMES; ++i) {
        input[2u * i] = (int16_t)(((i * 911u + 1703u) & 8191u) - 4096);
        input[2u * i + 1u] = (int16_t)(((i * 613u + 2309u) & 8191u) - 4096);
    }
    (void)ric_stereo_reverb_set_params(&reverb_state, 32112u, 9000u, 16384u,
                                       mode == 1u ? 1u : 0u);
    if (mode == 2u) ric_stereo_reverb_clear(&reverb_state);
    block_index = 0u;
    warmup = mode == 2u ? 0u : RIC_REVERB_BENCH_WARMUP;
}

int32_t ric_reverb_bench_start(ric_reverb_bench_result_t *out, uint32_t capacity)
{
    if (!out || capacity < RIC_REVERB_BENCH_CASES || active) return -1;
    results = out;
    case_index = 0u;
    active = 1u;
    configure_case(case_index);
    return 0;
}

int32_t ric_reverb_bench_step(ric_reverb_bench_ticks_fn ticks, uint32_t max_blocks)
{
    uint32_t done;
    if (!active || !ticks || !max_blocks) return -1;
    for (done = 0u; done < max_blocks; ++done) {
        uint32_t start, elapsed;
        ric_reverb_bench_result_t *r = &results[case_index];
        if (warmup) {
            if (ric_stereo_reverb_process(&reverb_state, input, output,
                                          RIC_REVERB_BENCH_FRAMES) != 0) {
                active = 0u; return -2;
            }
            --warmup;
            continue;
        }
        if (case_index == 2u && block_index == 0u)
            ric_stereo_reverb_clear(&reverb_state);
        start = ticks();
        if (ric_stereo_reverb_process(&reverb_state, input, output,
                                      RIC_REVERB_BENCH_FRAMES) != 0) {
            active = 0u; return -2;
        }
        elapsed = ticks() - start;
        if (elapsed > r->max_ticks) r->max_ticks = elapsed;
        r->total_ticks += elapsed;
        ++block_index;
        if (block_index >= RIC_REVERB_BENCH_BLOCKS) {
            uint32_t i;
            r->mode = case_index;
            r->frames = RIC_REVERB_BENCH_FRAMES;
            r->blocks = block_index;
            r->valid = 1u;
            for (i = 0; i < RIC_REVERB_BENCH_FRAMES * 2u; ++i) {
                if (output[i] > 32767 || output[i] < -32768) r->valid = 0u;
            }
            ++case_index;
            if (case_index == RIC_REVERB_BENCH_CASES) {
                active = 0u;
                return 1;
            }
            configure_case(case_index);
        }
    }
    return 0;
}
