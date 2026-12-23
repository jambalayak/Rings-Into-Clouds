// SPDX-License-Identifier: GPL-3.0-only
#include <assert.h>
#include <stdint.h>
#include <limits.h>
#include "firmware/src/rings_stereo_mid_side.h"

static void test_round_trip(void)
{
    const int32_t out[8] = { 0, 1, -1, 40000, -80001, INT32_MAX/2, INT32_MIN/2, 1234567 };
    const int32_t aux[8] = { 0, 0, 0, -20000, 80000, -INT32_MAX/2, INT32_MIN/2, -765432 };
    int32_t mid[8], side[8], left[8], right[8];
    assert(ric_rings_stereo_mid_side_split(out, aux, mid, side, 8u));
    assert(ric_rings_stereo_mid_side_reconstruct(mid, side, left, right, 8u));
    for (uint32_t i = 0; i < 8u; ++i) {
        assert(left[i] == out[i]);
        assert(right[i] == aux[i]);
    }
}

static void test_mono_insert_preserves_side(void)
{
    const int32_t out[3] = { 1000, -3000, 7000 };
    const int32_t aux[3] = { 500, 2000, -1000 };
    int32_t mid[3], side[3], left[3], right[3];
    const int32_t expected_side[3] = { 500, -5000, 8000 };
    assert(ric_rings_stereo_mid_side_split(out, aux, mid, side, 3u));
    for (uint32_t i = 0; i < 3u; ++i) {
        assert(side[i] == expected_side[i]);
        mid[i] = mid[i] > 0 ? mid[i] / 2 : mid[i] / 2;
    }
    assert(ric_rings_stereo_mid_side_reconstruct(mid, side, left, right, 3u));
    assert(left[0] == 1125 && right[0] == 625);
    assert(left[1] == -2250 && right[1] == 2750);
    assert(left[2] == 5500 && right[2] == -2500);
}

static void test_identical_ramp_on_mid_and_side(void)
{
    const int32_t out[4] = { 10000, -8000, 4000, -2000 };
    const int32_t aux[4] = { 2000, 3000, -1000, 500 };
    int32_t mid[4], side[4], left[4], right[4];
    int32_t gain_q15 = 32768;
    const int32_t target_q15 = 0;
    assert(ric_rings_stereo_mid_side_split(out, aux, mid, side, 4u));
    for (uint32_t i = 0; i < 4u; ++i) {
        gain_q15 -= 256; /* same PERF_SLOPE as perf_mute_sd() */
        mid[i] = (int32_t)(((int64_t)mid[i] * gain_q15) >> 15);
        side[i] = (int32_t)(((int64_t)side[i] * gain_q15) >> 15);
    }
    (void)target_q15;
    assert(ric_rings_stereo_mid_side_reconstruct(mid, side, left, right, 4u));
    /* Both channels use the same ramp; neither is hard-muted or phase-inverted. */
    assert(left[0] > 0 && right[0] > 0);
    assert(left[1] < 0 && right[1] < 0);
    assert(left[2] > 0 && right[2] < 0);
    assert(left[3] < 0 && right[3] < 0);
}

static void test_overflow_and_overlap_are_atomic(void)
{
    const int32_t out[2] = { INT32_MAX, 10 };
    const int32_t aux[2] = { 1, 20 };
    int32_t mid[2] = { 111, 222 }, side[2] = { 333, 444 };
    assert(!ric_rings_stereo_mid_side_split(out, aux, mid, side, 2u));
    assert(mid[0] == 111 && mid[1] == 222);
    assert(side[0] == 333 && side[1] == 444);
    assert(!ric_rings_stereo_mid_side_split(out, aux, mid, mid, 2u));
    assert(!ric_rings_stereo_mid_side_reconstruct(mid, side, out, out, 2u));
    assert(mid[0] == 111 && side[0] == 333);
}

int main(void)
{
    test_round_trip();
    test_mono_insert_preserves_side();
    test_identical_ramp_on_mid_and_side();
    test_overflow_and_overlap_are_atomic();
    return 0;
}
