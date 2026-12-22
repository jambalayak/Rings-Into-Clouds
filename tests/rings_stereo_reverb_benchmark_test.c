/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdint.h>
#include "rings_stereo_reverb_benchmark.h"

static uint32_t fake_ticks, tick_calls;
static uint32_t ticks(void)
{
    if ((tick_calls & 1u) == 0u) fake_ticks += 1u;
    else fake_ticks += 10u + ((tick_calls / 2u) % 3u);
    ++tick_calls;
    return fake_ticks;
}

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
        assert(result[i].total_ticks == (i == 0u || i == 3u ? 1407u : (i == 1u ? 1408u : 1409u)));
        assert(result[i].min_ticks == 10u);
        assert(result[i].p95_ticks == 12u);
        assert(result[i].max_ticks == 12u);
    }
    assert(ric_reverb_bench_step(ticks, 1u) == -1);
    assert(ric_reverb_bench_start(result, 3u) == -1);
    return 0;
}
