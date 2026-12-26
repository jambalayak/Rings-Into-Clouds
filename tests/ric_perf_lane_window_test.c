/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include "ric_perf_window.h"
int main(void)
{
    for (uint32_t held = 0; held <= 5; ++held)
        for (uint32_t tails = 0; tails <= 5; ++tails) {
            uint32_t expected = held + tails > 4 ? RIC_PERF_LANE_CLASSES :
                               tails ? (held ? 6u : 5u) : held;
            assert(ric_perf_lane_class(held | tails << 8) == expected);
        }
    assert(ric_perf_lane_class(1u << 16) == RIC_PERF_LANE_CLASSES);
    ric_perf_lane_window_t w = {0};
    uint32_t stage[RIC_PERF_STAGE_COUNT] = {1,2,3,4,5};
    ric_perf_record_lane(&w, 15, 16, stage);
    assert(w.block.count == 1 && w.block.dsp_sum == 15 && w.block.block_sum == 16);
    for (uint32_t i = 0; i < RIC_PERF_STAGE_COUNT; ++i) assert(w.stage_sum[i] == i+1);
    ric_perf_record_lane(&w, 14, 16, stage);
    ric_perf_record_lane(&w, 15, 14, stage);
    ric_perf_record_lane(&w, 15, RIC_PERF_MAX_TICKS+1u, stage);
    assert(w.block.outliers == 3 && w.block.count == 1 && w.stage_sum[4] == 5);
    uint32_t zero[RIC_PERF_STAGE_COUNT] = {0};
    ric_perf_record_lane(&w, 20, 20, zero); /* profile OFF */
    assert(w.block.count == 2 && w.block.dsp_sum == 35 && w.stage_sum[4] == 5);
    ric_perf_lane_window_t ceiling = {0};
    stage[0] = RIC_PERF_MAX_TICKS;
    for (uint32_t i = 1; i < RIC_PERF_STAGE_COUNT; ++i) stage[i] = 0;
    for (uint32_t i = 0; i < RIC_PERF_WINDOW_BLOCKS; ++i)
        ric_perf_record_lane(&ceiling, RIC_PERF_MAX_TICKS, RIC_PERF_MAX_TICKS, stage);
    assert(ceiling.block.count == RIC_PERF_WINDOW_BLOCKS);
    assert(ceiling.stage_sum[0] == RIC_PERF_MAX_TICKS * RIC_PERF_WINDOW_BLOCKS);
    ric_perf_record_lane(&ceiling, 0, 0, zero);
    assert(ceiling.block.count == RIC_PERF_WINDOW_BLOCKS);
    return 0;
}
