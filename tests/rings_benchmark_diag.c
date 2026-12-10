// SPDX-License-Identifier: GPL-3.0-only
// Standalone Rings benchmark screen. Included only by the diagnostic firmware.
#include <stdint.h>
#include <stdio.h>
#include "../tools/rings_delay_test/rings_benchmark_runner.h"

static uint32_t rings_bench_read_ticks(void)
{
    return fm1_ticks();
}

static void rings_bench_diag_boot(void)
{
    static const char *const model_names[5] = {
        "MODAL", "SYMP", "STRING", "FM", "Q-SYMP"
    };
    ric_rings_bench_result_t results[RIC_RINGS_BENCH_CASES];
    char line[56];
    int32_t status;
    uint32_t model;

    lcd_fill(0, 0, 240, 240, UI_CRASH_BG);
    draw_text_line(0, 7, 240, &AF_M, "RINGS BENCHMARK", UI_CRASH_INK, UI_CRASH_BG, 1);
#if FELUCCA_RINGS_BENCH_PACKED24
    draw_text_line(8, 26, 224, &AF_S, "PACKED-24 STORAGE", UI_CRASH_INK, UI_CRASH_BG, 0);
#else
    draw_text_line(8, 26, 224, &AF_S, "FLOAT STORAGE", UI_CRASH_INK, UI_CRASH_BG, 0);
#endif
    draw_text_line(8, 39, 224, &AF_S, "HARBOR EMULATOR ONLY - RAW TICKS", UI_CRASH_INK, UI_CRASH_BG, 0);

    status = ric_rings_bench_start(results, RIC_RINGS_BENCH_CASES);
    while (status == 0) {
        status = ric_rings_bench_step(rings_bench_read_ticks, 8u);
        fm1_wdt_feed();
    }
    if (status != 1 || ric_rings_bench_cases_completed() != RIC_RINGS_BENCH_CASES) {
        snprintf(line, sizeof line, "BENCHMARK FAILED: %ld", (long)status);
        draw_text_line(8, 75, 224, &AF_M, line, UI_CRASH_INK, UI_CRASH_BG, 0);
        return;
    }

    draw_text_line(8, 56, 224, &AF_S, "MODEL      1V       2V       4V", UI_CRASH_INK, UI_CRASH_BG, 0);
    for (model = 0; model < 5u; ++model) {
        const ric_rings_bench_result_t *one = &results[model * 3u];
        const ric_rings_bench_result_t *two = &results[model * 3u + 1u];
        const ric_rings_bench_result_t *four = &results[model * 3u + 2u];
        if (!one->valid || !two->valid || !four->valid) {
            snprintf(line, sizeof line, "%s INVALID OUTPUT", model_names[model]);
        } else {
            snprintf(line, sizeof line, "%-5s %7lu %7lu %7lu",
                     model_names[model],
                     (unsigned long)one->elapsed_ticks,
                     (unsigned long)two->elapsed_ticks,
                     (unsigned long)four->elapsed_ticks);
        }
        draw_text_line(8, 73 + (int32_t)model * 20, 224, &AF_S,
                       line, UI_CRASH_INK, UI_CRASH_BG, 0);
    }
    snprintf(line, sizeof line, "PART STORAGE: %lu BYTES",
             (unsigned long)ric_rings_bench_part_bytes());
    draw_text_line(8, 180, 224, &AF_S, line, UI_CRASH_INK, UI_CRASH_BG, 0);
    draw_text_line(8, 198, 224, &AF_S, "EMULATOR TICKS ARE NOT CPU CYCLES", UI_CRASH_INK, UI_CRASH_BG, 0);
    draw_text_line(8, 212, 224, &AF_S, "NOT FM-1 HARDWARE PERFORMANCE", UI_CRASH_INK, UI_CRASH_BG, 0);
}
