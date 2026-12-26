/* SPDX-License-Identifier: GPL-3.0-only */
/* Host regression: measurement accounting must not silently wrap. */
#include <assert.h>
#include "ric_perf_window.h"
int main(void) {
    ric_perf_window_t w = {0};
    ric_perf_record(&w, 2, 1);
    ric_perf_record(&w, 0, RIC_PERF_MAX_TICKS + 1u);
    assert(w.count == 0 && w.outliers == 2 && w.block_sum == 0);
    w.outliers = UINT32_MAX - 1u;
    ric_perf_record(&w, 2, 1);
    ric_perf_record(&w, 2, 1);
    assert(w.outliers == UINT32_MAX);
    for (uint32_t i = 0; i < RIC_PERF_WINDOW_BLOCKS; ++i)
        ric_perf_record(&w, RIC_PERF_MAX_TICKS, RIC_PERF_MAX_TICKS);
    assert(w.count == RIC_PERF_WINDOW_BLOCKS);
    assert(w.dsp_sum == UINT32_MAX - UINT32_MAX % RIC_PERF_WINDOW_BLOCKS);
    assert(w.block_sum == w.dsp_sum && w.block_peak == RIC_PERF_MAX_TICKS);
    ric_perf_record(&w, 0, 0);
    assert(w.count == RIC_PERF_WINDOW_BLOCKS && w.block_sum == w.dsp_sum);
    return 0;
}
