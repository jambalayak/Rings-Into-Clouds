/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdint.h>
#include "rings_stereo_reverb_benchmark.h"

static uint32_t fake_ticks;
static uint32_t ticks(void) { fake_ticks += 10u; return fake_ticks; }

int main(void)
{
    ric_reverb_bench_result_t result[4] = {{0}};
    int32_t status = ric_reverb_bench_start(result, 4u);
    assert(status == 0);
    while (status == 0) status = ric_reverb_bench_step(ticks, 4u);
    assert(status == 1);
    for (uint32_t i = 0; i < 4u; ++i) {
        assert(result[i].mode == i);
        assert(result[i].valid == 1u);
        assert(result[i].frames == 24u);
        assert(result[i].blocks == 128u);
        assert(result[i].total_ticks == 1280u);
        assert(result[i].min_ticks == 10u);
        assert(result[i].p95_ticks == 10u);
        assert(result[i].max_ticks == 10u);
    }
    assert(ric_reverb_bench_step(ticks, 1u) == -1);
    assert(ric_reverb_bench_start(result, 3u) == -1);
    return 0;
}
