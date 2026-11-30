/* SPDX-License-Identifier: GPL-3.0-only
 * Host tests for the exact 272/375 Rings-to-Clouds frame clock.
 */
#include <stdint.h>
#include <stdio.h>
#include "rings_clouds_rate.h"

#define CHECK(x, label) do { if (!(x)) { \
    fprintf(stderr, "FAIL: %s (line %d)\\n", label, __LINE__); return 1; \
} } while (0)

int main(void)
{
    ric_clouds_rate_clock_t whole, chunked;
    ric_clouds_rate_clock_reset(&whole);
    ric_clouds_rate_clock_reset(&chunked);

    CHECK(ric_clouds_rate_clock_advance(&whole, 375u) == 272u,
          "375 source frames produce exactly 272 destination frames");
    CHECK(whole.phase == 0u, "one rational period returns to phase zero");
    CHECK(whole.input_frames == 375u && whole.output_frames == 272u,
          "whole-period counters");

    uint32_t total = 0u;
    uint16_t first_phase = RIC_CLOUDS_RATE_NO_OUTPUT;
    for (uint32_t i = 0u; i < 375u; ++i) {
        uint16_t phase = ric_clouds_rate_clock_step(&chunked);
        if (phase != RIC_CLOUDS_RATE_NO_OUTPUT) {
            if (first_phase == RIC_CLOUDS_RATE_NO_OUTPUT)
                first_phase = phase;
            ++total;
        }
    }
    CHECK(total == 272u, "single-frame stepping has exact ratio");
    CHECK(first_phase == 103u, "first output selects the exact polyphase row");
    CHECK(chunked.phase == whole.phase &&
          chunked.output_frames == whole.output_frames,
          "chunking does not change rational phase");

    ric_clouds_rate_clock_reset(&whole);
    uint32_t blocks = 0u;
    for (uint32_t i = 0u; i < 10000u; ++i)
        blocks += ric_clouds_rate_clock_advance(&whole, 128u);
    CHECK(whole.input_frames == 1280000u, "long-run source frame count");
    CHECK(whole.output_frames == 1280000u * 272u / 375u,
          "long-run output count has no drift");
    CHECK(whole.phase == (1280000u * 272u) % 375u,
          "long-run phase remains exact");
    CHECK(blocks == whole.output_frames, "block totals equal clock total");

    CHECK(ric_clouds_rate_clock_advance(0, 128u) == 0u,
          "null clock rejected");
    puts("PASS: exact 272/375 frame clock, block invariance and long-run drift");
    return 0;
}
