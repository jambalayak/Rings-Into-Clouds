/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdint.h>
#include "rings_stereo_reverb_benchmark.h"

static uint32_t fake_ticks;
static uint32_t ticks(void) { fake_ticks += 10u; return fake_ticks; }

int main(void)
{
    ric_reverb_bench_result_t result[3] = {{0}};
    int32_t status = ric_reverb_bench_start(result, 3u);
    assert(status == 0);
    while (status == 0) status = ric_reverb_bench_step(ticks, 4u);
    assert(status == 1);
    assert(result[0].mode == 0u && result[1].mode == 1u && result[2].mode == 2u);
    for (uint32_t i = 0; i < 3u; ++i) {
        assert(result[i].valid == 1u);
        assert(result[i].frames == 24u);
        assert(result[i].blocks == 128u);
        assert(result[i].total_ticks == 1280u);
        assert(result[i].max_ticks == 10u);
    }
    assert(ric_reverb_bench_step(ticks, 1u) == -1);
    assert(ric_reverb_bench_start(result, 2u) == -1);
    return 0;
}
