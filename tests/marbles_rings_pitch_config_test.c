/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdint.h>
#include "../firmware/src/marbles_rings_pitch_config.h"

volatile marbles_rings_pitch_config_t marbles_rings_pitch_config = {
    MARBLES_RINGS_PITCH_SPAN_DEFAULT
};

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\\n", __LINE__, #x); ++failures; } } while (0)

int main(void)
{
    CHECK(marbles_rings_pitch_span_get() == 12u);
    marbles_rings_pitch_span_set(0u);
    CHECK(marbles_rings_pitch_span_get() == 0u);
    marbles_rings_pitch_span_set(1u);
    CHECK(marbles_rings_pitch_span_get() == 1u);
    marbles_rings_pitch_span_set(24u);
    CHECK(marbles_rings_pitch_span_get() == 24u);
    marbles_rings_pitch_span_set(48u);
    CHECK(marbles_rings_pitch_span_get() == 48u);
    marbles_rings_pitch_span_set(49u);
    CHECK(marbles_rings_pitch_span_get() == 48u);
    marbles_rings_pitch_span_set(255u);
    CHECK(marbles_rings_pitch_span_get() == 48u);
    if (failures) return 1;
    puts("Marbles Rings pitch-span configuration: all tests passed");
    return 0;
}
