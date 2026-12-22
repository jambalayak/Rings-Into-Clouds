/* SPDX-License-Identifier: GPL-3.0-only
 * Standalone FM-1 stereo reverb benchmark display. Diagnostic build only. */
#include <stdint.h>
#include "rings_stereo_reverb_benchmark.h"

static uint32_t reverb_bench_ticks(void) { return fm1_ticks(); }
static uint32_t reverb_diag_append(char *dst, uint32_t at, const char *src)
{
    while (*src && at < 53u) dst[at++] = *src++;
    return at;
}
static uint32_t reverb_diag_number(char *dst, uint32_t at, uint32_t value)
{
    char digits[10]; uint32_t n = 0u;
    do { digits[n++] = (char)('0' + value % 10u); value /= 10u; } while (value && n < sizeof digits);
    while (n && at < 53u) dst[at++] = digits[--n];
    return at;
}
void rings_reverb_bench_diag_boot(void)
{
    static const char *const names[3] = {"WET", "BYPASS", "CLEAR"};
    ric_reverb_bench_result_t result[3] = {{0}};
    char line[56]; uint32_t i; int32_t status;
    lcd_fill(0, 0, 240, 240, UI_CRASH_BG);
    draw_text_line(0, 7, 240, &AF_M, "STEREO REVERB BENCH", UI_CRASH_INK, UI_CRASH_BG, 1);
    draw_text_line(8, 26, 224, &AF_S, "24 FRAMES / BLOCK - TIMER4 24 MHZ", UI_CRASH_INK, UI_CRASH_BG, 0);
    draw_text_line(8, 39, 224, &AF_S, "RAW TICKS - HARBOR EMULATOR ONLY", UI_CRASH_INK, UI_CRASH_BG, 0);
    status = ric_reverb_bench_start(result, 3u);
    while (status == 0) { status = ric_reverb_bench_step(reverb_bench_ticks, 4u); fm1_wdt_feed(); }
    if (status != 1) {
        draw_text_line(8, 75, 224, &AF_M, "BENCHMARK FAILED", UI_CRASH_INK, UI_CRASH_BG, 0);
        return;
    }
    for (i = 0; i < 3u; ++i) {
        uint32_t at = 0u;
        at = reverb_diag_append(line, at, names[i]);
        at = reverb_diag_append(line, at, " MAX ");
        at = reverb_diag_number(line, at, result[i].max_ticks);
        at = reverb_diag_append(line, at, " TOTAL ");
        at = reverb_diag_number(line, at, result[i].total_ticks);
        line[at] = 0;
        draw_text_line(8, 70 + (int32_t)i * 24, 224, &AF_S, line, UI_CRASH_INK, UI_CRASH_BG, 0);
    }
    draw_text_line(8, 157, 224, &AF_S, "128 BLOCKS X 24 STEREO FRAMES", UI_CRASH_INK, UI_CRASH_BG, 0);
    draw_text_line(8, 178, 224, &AF_S, "TICKS / 24 = MICROSECONDS", UI_CRASH_INK, UI_CRASH_BG, 0);
    draw_text_line(8, 199, 224, &AF_S, "EMULATOR TICKS ARE NOT CPU CYCLES", UI_CRASH_INK, UI_CRASH_BG, 0);
    draw_text_line(8, 213, 224, &AF_S, "NOT FM-1 HARDWARE PERFORMANCE", UI_CRASH_INK, UI_CRASH_BG, 0);
}
