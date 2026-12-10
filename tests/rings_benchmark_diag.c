// SPDX-License-Identifier: GPL-3.0-only
// Standalone Rings benchmark screen. Included only by the diagnostic firmware.
#include <stdint.h>
#include "../tools/rings_delay_test/rings_benchmark_runner.h"

static uint32_t rings_bench_diag_append(char *dst, uint32_t at, const char *src)
{
    while (*src && at < 54u)
        dst[at++] = *src++;
    return at;
}

static uint32_t rings_bench_number(char *dst, uint32_t at, uint32_t value)
{
    char digits[10];
    uint32_t n = 0u;
    do {
        digits[n++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value && n < sizeof digits);
    while (n && at < 54u)
        dst[at++] = digits[--n];
    return at;
}

static uint32_t rings_bench_read_ticks(void)
{
    return fm1_ticks();
}

static void rings_bench_diag_append(char *dst, uint32_t capacity, const char *src)
{
    uint32_t n = 0u, i = 0u;
    while (n + 1u < capacity && dst[n])
        ++n;
    while (n + 1u < capacity && src[i])
        dst[n++] = src[i++];
    dst[n] = 0;
}

static void rings_bench_diag_append_number(char *dst, uint32_t capacity, int32_t value)
{
    char digits[12];
    fmt_int(digits, value);
    rings_bench_diag_append(dst, capacity, digits);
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
        draw_text_line(8, 75, 224, &AF_M, "BENCHMARK FAILED", UI_CRASH_INK, UI_CRASH_BG, 0);
        return;
    }

    draw_text_line(8, 56, 224, &AF_S, "MODEL      1V       2V       4V", UI_CRASH_INK, UI_CRASH_BG, 0);
    for (model = 0; model < 5u; ++model) {
        const ric_rings_bench_result_t *one = &results[model * 3u];
        const ric_rings_bench_result_t *two = &results[model * 3u + 1u];
        const ric_rings_bench_result_t *four = &results[model * 3u + 2u];
        uint32_t at = 0u;
        line[0] = 0;
        at = rings_bench_diag_append(line, at, model_names[model]);
        at = rings_bench_diag_append(line, at, " ");
        if (!one->valid || !two->valid || !four->valid) {
            at = rings_bench_diag_append(line, at, "INVALID OUTPUT");
            line[at] = 0;
        } else {
            at = rings_bench_number(line, at, one->elapsed_ticks);
            at = rings_bench_diag_append(line, at, " ");
            at = rings_bench_number(line, at, two->elapsed_ticks);
            at = rings_bench_diag_append(line, at, " ");
            at = rings_bench_number(line, at, four->elapsed_ticks);
            line[at] = 0;
        }
        draw_text_line(8, 73 + (int32_t)model * 20, 224, &AF_S,
                       line, UI_CRASH_INK, UI_CRASH_BG, 0);
    }
    {
        uint32_t at = rings_bench_diag_append(line, 0u, "PART STORAGE: ");
        at = rings_bench_number(line, at, ric_rings_bench_part_bytes());
        at = rings_bench_diag_append(line, at, " BYTES");
        line[at] = 0;
    }
    draw_text_line(8, 180, 224, &AF_S, line, UI_CRASH_INK, UI_CRASH_BG, 0);
    draw_text_line(8, 198, 224, &AF_S, "EMULATOR TICKS ARE NOT CPU CYCLES", UI_CRASH_INK, UI_CRASH_BG, 0);
    draw_text_line(8, 212, 224, &AF_S, "NOT FM-1 HARDWARE PERFORMANCE", UI_CRASH_INK, UI_CRASH_BG, 0);
}
