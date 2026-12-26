/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef RIC_PERF_WINDOW_H
#define RIC_PERF_WINDOW_H
#include <stdint.h>
/* Fixed-size measurement windows: sums fit in uint32_t even if a guest
 * block takes far longer than its deadline. Never divide on the audio path. */
#define RIC_PERF_WINDOW_BLOCKS 1024u
#define RIC_PERF_MAX_TICKS (UINT32_MAX / RIC_PERF_WINDOW_BLOCKS)
typedef struct {
    uint32_t count, dsp_sum, block_sum, block_peak, outliers;
} ric_perf_window_t;
static inline void ric_perf_record(ric_perf_window_t *w, uint32_t dsp, uint32_t block)
{
    if (w->count == RIC_PERF_WINDOW_BLOCKS) return;
    if (dsp > block || block > RIC_PERF_MAX_TICKS) {
        if (w->outliers != UINT32_MAX) ++w->outliers;
        return;
    }
    ++w->count;
    w->dsp_sum += dsp;
    w->block_sum += block;
    if (block > w->block_peak) w->block_peak = block;
}
/* Exclusive excitation diagnostic: disjoint, final-state classes.
 * 0..4 owned lanes, 5 release-only, 6 mixed owned/released. Invalid input
 * fails closed. Counts are a post-render observation, not a time estimate. */
#define RIC_PERF_LANE_CLASSES 7u
#define RIC_PERF_STAGE_COUNT 5u
static inline uint32_t ric_perf_lane_class(uint32_t packed)
{
    uint32_t owned = packed & 255u, tails = (packed >> 8) & 255u;
    if ((packed >> 16) || owned + tails > 4u) return RIC_PERF_LANE_CLASSES;
    return tails ? (owned ? 6u : 5u) : owned;
}
typedef struct {
    ric_perf_window_t block;
    uint32_t stage_sum[RIC_PERF_STAGE_COUNT];
} ric_perf_lane_window_t;
static inline void ric_perf_record_lane(ric_perf_lane_window_t *w,
                                  uint32_t dsp, uint32_t block, const uint32_t *stage)
{
    if (w->block.count == RIC_PERF_WINDOW_BLOCKS) return;
    uint32_t remaining = dsp;
    if (dsp <= block && block <= RIC_PERF_MAX_TICKS) {
        for (uint32_t i = 0; i < RIC_PERF_STAGE_COUNT; ++i) {
            if (stage[i] > remaining) goto reject;
            remaining -= stage[i];
        }
        ric_perf_record(&w->block, dsp, block);
        for (uint32_t i = 0; i < RIC_PERF_STAGE_COUNT; ++i)
            w->stage_sum[i] += stage[i];
        return;
    }
reject:
    if (w->block.outliers != UINT32_MAX) ++w->block.outliers;
}
#endif
