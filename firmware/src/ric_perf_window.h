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
#endif
