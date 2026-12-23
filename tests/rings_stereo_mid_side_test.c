// SPDX-License-Identifier: GPL-3.0-only
#include <assert.h>
#include <stdint.h>
#include <limits.h>
#include <math.h>
#include "firmware/src/rings_stereo_mid_side.h"
#include "firmware/src/rings_stereo_render.h"
#include "firmware/src/rings_effect_tail.h"

typedef struct {
    int32_t gain_q15;
    uint32_t calls;
    uint32_t order;
} stage_context_t;

static void mono_insert_half(void *opaque, int32_t *mid, uint32_t frames)
{
    stage_context_t *ctx = (stage_context_t *)opaque;
    assert(ctx->order == 0u);
    ctx->order = 1u;
    for (uint32_t i = 0; i < frames; ++i)
        mid[i] /= 2;
}

static void shared_mute_ramp(void *opaque, int32_t *mid, int32_t *side,
                             uint32_t frames)
{
    stage_context_t *ctx = (stage_context_t *)opaque;
    assert(ctx->order == 1u);
    ctx->order = 2u;
    ++ctx->calls;
    for (uint32_t i = 0; i < frames; ++i) {
        ctx->gain_q15 -= 256; /* PERF_SLOPE: one ramp applied to both signals */
        mid[i] = (int32_t)(((int64_t)mid[i] * ctx->gain_q15) >> 15);
        side[i] = (int32_t)(((int64_t)side[i] * ctx->gain_q15) >> 15);
    }
}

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
    int32_t out[3] = { 1000, -3000, 7000 };
    int32_t aux[3] = { 500, 2000, -1000 };
    int32_t mid[3], side[3];
    stage_context_t ctx = { 32768, 0u, 0u };
    assert(ric_rings_stereo_mid_side_process(
        out, aux, mid, side, 3u, mono_insert_half, 0, &ctx));
    assert(ctx.order == 1u && ctx.calls == 0u);
    assert(out[0] == 625 && aux[0] == 125);
    assert(out[1] == -2750 && aux[1] == 2250);
    assert(out[2] == 5500 && aux[2] == -2500);
}

static void test_mute_ramp_runs_after_insert_on_both_components(void)
{
    int32_t out[4] = { 10000, -8000, 4000, -2000 };
    int32_t aux[4] = { 2000, 3000, -1000, 500 };
    int32_t mid[4], side[4];
    stage_context_t ctx = { 32768, 0u, 0u };
    assert(ric_rings_stereo_mid_side_process(
        out, aux, mid, side, 4u, mono_insert_half, shared_mute_ramp, &ctx));
    assert(ctx.order == 2u && ctx.calls == 1u);
    /* Mono insert halves the sum; the same ramp then gates mid and side. */
    assert(out[0] > 0 && aux[0] < 0);
    assert(out[1] < 0 && aux[1] > 0);
    assert(out[2] > 0 && aux[2] < 0);
    assert(out[3] < 0 && aux[3] > 0);
}


static void test_full_float_to_mid_side_to_level_pan_pipeline(void)
{
    const float rings_out[2] = { 0.5f, -0.25f };
    const float rings_aux[2] = { 0.25f, 0.5f };
    int32_t mix_l[2] = { 0, 0 }, mix_r[2] = { 0, 0 };
    int32_t converted_out[2], converted_aux[2], mid[2], side[2];
    stage_context_t ctx = { 32768, 0u, 0u };
    assert(ric_rings_render_mix_stereo_mid_side(
        mix_l, mix_r, rings_out, rings_aux,
        converted_out, converted_aux, mid, side,
        2u, 4096, 0, mono_insert_half, 0, &ctx) == 10500);
    assert(ctx.order == 1u);
    assert(mix_l[0] == 7500 && mix_r[0] == 1500);
    assert(mix_l[1] == -7500 && mix_r[1] == 10500);

    /* A bad late float rejects before either master accumulator is touched. */
    {
        const float bad_aux[2] = { 0.0f, NAN };
        mix_l[0] = mix_l[1] = 123;
        mix_r[0] = mix_r[1] = -456;
        assert(ric_rings_render_mix_stereo_mid_side(
            mix_l, mix_r, rings_out, bad_aux,
            converted_out, converted_aux, mid, side,
            2u, 4096, 0, 0, 0, 0) == -1);
        assert(mix_l[0] == 123 && mix_l[1] == 123);
        assert(mix_r[0] == -456 && mix_r[1] == -456);
    }
}


typedef struct {
    int32_t previous;
    uint32_t calls;
} tail_insert_context_t;

static void mono_insert_with_one_block_tail(void *opaque, int32_t *mid,
                                            uint32_t frames)
{
    tail_insert_context_t *ctx = (tail_insert_context_t *)opaque;
    ++ctx->calls;
    for (uint32_t i = 0; i < frames; ++i) {
        int32_t input = mid[i];
        mid[i] += ctx->previous / 2;
        ctx->previous = input;
    }
}

static void test_compact_two_buffer_pipeline(void)
{
    const float rings_out[2] = { 0.5f, -0.25f };
    const float rings_aux[2] = { 0.25f, 0.5f };
    int32_t mix_l[2] = { 0, 0 }, mix_r[2] = { 0, 0 };
    int32_t mid[2], side[2];
    stage_context_t ctx = { 32768, 0u, 0u };
    assert(ric_rings_render_mix_stereo_mid_side_compact(
        mix_l, mix_r, rings_out, rings_aux, mid, side,
        2u, 4096, 0, mono_insert_half, 0, &ctx) == 10500);
    assert(ctx.order == 1u);
    assert(mix_l[0] == 7500 && mix_r[0] == 1500);
    assert(mix_l[1] == -7500 && mix_r[1] == 10500);

    {
        const float bad_aux[2] = { 0.0f, NAN };
        mix_l[0] = mix_l[1] = 123;
        mix_r[0] = mix_r[1] = -456;
        mid[0] = 111; mid[1] = 222;
        side[0] = 333; side[1] = 444;
        assert(ric_rings_render_mix_stereo_mid_side_compact(
            mix_l, mix_r, rings_out, bad_aux, mid, side,
            2u, 4096, 0, 0, 0, 0) == -1);
        assert(mix_l[0] == 123 && mix_l[1] == 123);
        assert(mix_r[0] == -456 && mix_r[1] == -456);
        assert(mid[0] == 111 && mid[1] == 222);
        assert(side[0] == 333 && side[1] == 444);
    }
}

static void test_insert_tail_continues_on_zero_rings_block(void)
{
    int32_t out[1] = { 1000 }, aux[1] = { 0 }, mid[1], side[1];
    tail_insert_context_t ctx = { 0, 0u };
    assert(ric_rings_stereo_mid_side_process(
        out, aux, mid, side, 1u, mono_insert_with_one_block_tail, 0, &ctx));
    assert(out[0] == 1000 && aux[0] == 0);
    assert(ctx.calls == 1u && ctx.previous == 1000);

    /* No Rings voice signal remains, but the caller continues the insert
     * callback so its stateful tail is rendered into the next stereo block. */
    out[0] = 0;
    aux[0] = 0;
    assert(ric_rings_stereo_mid_side_process(
        out, aux, mid, side, 1u, mono_insert_with_one_block_tail, 0, &ctx));
    assert(ctx.calls == 2u);
    assert(out[0] == 250 && aux[0] == 250);
}


static void test_effect_tail_policy_matches_legacy_lifecycle(void)
{
    uint8_t tail = 0u;
    /* Active Rings audio refreshes the same legacy 64-block insert tail. */
    assert(ric_rings_effect_tail_continue(&tail, 1, 1, 1));
    assert(tail == 64u);
    /* Silent blocks keep the stateful insert alive while counting down. */
    for (uint32_t i = 0u; i < 63u; ++i)
        assert(ric_rings_effect_tail_continue(&tail, 0, 1, 1));
    assert(tail == 1u);
    assert(!ric_rings_effect_tail_continue(&tail, 0, 1, 1));
    assert(tail == 0u);

    /* DIST-only follows the existing shorter 16-block tail. */
    assert(ric_rings_effect_tail_continue(&tail, 1, 1, 0));
    assert(tail == 16u);
    for (uint32_t i = 0u; i < 15u; ++i)
        assert(ric_rings_effect_tail_continue(&tail, 0, 1, 0));
    assert(tail == 1u);
    assert(!ric_rings_effect_tail_continue(&tail, 0, 1, 0));

    /* With no configured effects, silent blocks stop immediately. */
    assert(ric_rings_effect_tail_continue(&tail, 1, 0, 0));
    assert(!ric_rings_effect_tail_continue(&tail, 0, 0, 0));
    assert(tail == 16u); /* Disabled effects stop without consuming the timer. */
    assert(!ric_rings_effect_tail_continue(0, 1, 1, 1));
}

static void test_overflow_and_overlap_are_atomic(void)
{
    int32_t out[2] = { INT32_MAX, 10 };
    int32_t aux[2] = { 1, 20 };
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
    test_mute_ramp_runs_after_insert_on_both_components();
    test_full_float_to_mid_side_to_level_pan_pipeline();
    test_compact_two_buffer_pipeline();
    test_insert_tail_continues_on_zero_rings_block();
    test_effect_tail_policy_matches_legacy_lifecycle();
    test_overflow_and_overlap_are_atomic();
    return 0;
}
