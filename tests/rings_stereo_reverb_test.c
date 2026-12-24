/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "rings_stereo_reverb.h"

static void test_size_and_defaults(void)
{
    ric_stereo_reverb_t r;
    ric_stereo_reverb_init(&r);
    assert(sizeof(r.delay_0) + sizeof(r.delay_1) +
           sizeof(r.delay_2) + sizeof(r.delay_3) == RIC_REVERB_MEMORY_BYTES);
    assert(sizeof(r) <= 7000u);
    assert(r.feedback_q15 == 24576u && r.damping_q15 == 12000u);
    assert(r.mix_q15 == 8192u && !r.bypass);
    assert(!ric_stereo_reverb_tail_active(&r));
}

static void test_silent_idle_sleeps_and_wakes(void)
{
    ric_stereo_reverb_t r;
    int16_t in[2u * 24u] = {0}, out[2u * 24u];
    ric_stereo_reverb_init(&r);
    for (uint32_t i = 0u; i < 48u; ++i) out[i] = 1234;
    assert(r.sleeping == 1u);
    assert(ric_stereo_reverb_process(&r, in, out, 24u) == 0);
    assert(r.sleeping == 1u && !ric_stereo_reverb_tail_active(&r));
    assert(r.write_0 == 0u && r.write_1 == 0u &&
           r.write_2 == 0u && r.write_3 == 0u);
    for (uint32_t i = 0u; i < 48u; ++i) assert(out[i] == 0);

    in[0] = 16000;
    assert(ric_stereo_reverb_process(&r, in, out, 1u) == 0);
    assert(r.sleeping == 0u && ric_stereo_reverb_tail_active(&r));
    assert(r.write_0 == 1u);

    ric_stereo_reverb_clear(&r);
    memset(in, 0, sizeof in);
    for (uint32_t i = 0u; i < 48u; ++i) out[i] = 1234;
    assert(ric_stereo_reverb_process(&r, in, out, 24u) == 0);
    assert(r.sleeping == 1u && !ric_stereo_reverb_tail_active(&r));
    assert(r.write_0 == 0u && r.write_1 == 0u &&
           r.write_2 == 0u && r.write_3 == 0u);
    for (uint32_t i = 0u; i < 48u; ++i) assert(out[i] == 0);

    in[1] = -12000;
    assert(ric_stereo_reverb_process(&r, in, out, 1u) == 0);
    assert(r.sleeping == 0u && ric_stereo_reverb_tail_active(&r));
    assert(r.write_0 == 1u);
}

static void test_dry_and_bypass_keep_tails(void)
{
    ric_stereo_reverb_t r;
    int16_t in[2u * 1800u] = {}, out[2u * 1800u] = {};
    ric_stereo_reverb_init(&r);
    in[0] = 24000;
    assert(ric_stereo_reverb_process(&r, in, out, 1u) == 0);
    assert(ric_stereo_reverb_tail_active(&r));
    {
        int16_t overlap[4] = {1000, -1000, 0, 0};
        assert(ric_stereo_reverb_process(&r, overlap, overlap + 1, 1u) == -1);
        assert(overlap[1] == -1000);
        assert(ric_stereo_reverb_tail_active(&r));
    }
    assert(ric_stereo_reverb_set_params(&r, 30000u, 10000u, 32767u, 1u) == 0);
    memset(in, 0, sizeof in);
    memset(out, 0, sizeof out);
    assert(ric_stereo_reverb_process(&r, in, out, 1800u) == 0);
    for (uint32_t i = 0; i < 3600u; ++i) assert(out[i] == 0);
    assert(ric_stereo_reverb_tail_active(&r));
    assert(ric_stereo_reverb_set_params(&r, 30000u, 10000u, 32767u, 0u) == 0);
    assert(ric_stereo_reverb_process(&r, in, out, 1800u) == 0);
    assert(ric_stereo_reverb_tail_active(&r));
}

static void test_stereo_decay_is_bounded(void)
{
    ric_stereo_reverb_t r;
    int16_t in[2u * 256u] = {}, out[2u * 256u] = {};
    uint32_t peak = 0u;
    ric_stereo_reverb_init(&r);
    assert(ric_stereo_reverb_set_params(&r, RIC_REVERB_MAX_FEEDBACK_Q15,
                                        0u, 32767u, 0u) == 0);
    in[0] = 30000;
    in[1] = -18000;
    assert(ric_stereo_reverb_process(&r, in, out, 1u) == 0);
    memset(in, 0, sizeof in);
    for (uint32_t b = 0; b < 200u; ++b) {
        assert(ric_stereo_reverb_process(&r, in, out, 256u) == 0);
        for (uint32_t i = 0; i < 512u; ++i) {
            uint32_t a = (uint32_t)(out[i] < 0 ? -out[i] : out[i]);
            if (a > peak) peak = a;
        }
    }
    assert(peak <= 32768u);
    assert(ric_stereo_reverb_tail_active(&r));
}


static void test_zero_wet_mix_is_bit_exact_dry(void)
{
    ric_stereo_reverb_t r;
    int16_t in[2u * 64u], out[2u * 64u];
    for (uint32_t i = 0; i < 128u; ++i)
        in[i] = (int16_t)((int32_t)(i * 521u % 65536u) - 32768);
    ric_stereo_reverb_init(&r);
    assert(ric_stereo_reverb_set_params(&r, 25000u, 12000u, 0u, 0u) == 0);
    assert(ric_stereo_reverb_process(&r, in, out, 64u) == 0);
    for (uint32_t i = 0; i < 128u; ++i) assert(out[i] == in[i]);
}

static void test_fragmented_blocks_match_whole_block(void)
{
    ric_stereo_reverb_t whole, split;
    int16_t in[2u * 192u], a[2u * 192u], b[2u * 192u];
    for (uint32_t i = 0; i < 384u; ++i)
        in[i] = (int16_t)((int32_t)(i * 977u % 65536u) - 32768);
    ric_stereo_reverb_init(&whole);
    ric_stereo_reverb_init(&split);
    assert(ric_stereo_reverb_set_params(&whole, 29000u, 10000u, 24000u, 0u) == 0);
    assert(ric_stereo_reverb_set_params(&split, 29000u, 10000u, 24000u, 0u) == 0);
    assert(ric_stereo_reverb_process(&whole, in, a, 192u) == 0);
    assert(ric_stereo_reverb_process(&split, in, b, 37u) == 0);
    assert(ric_stereo_reverb_process(&split, in + 74u, b + 74u, 91u) == 0);
    assert(ric_stereo_reverb_process(&split, in + 256u, b + 256u, 64u) == 0);
    assert(memcmp(a, b, sizeof a) == 0);
}

static void test_tail_activity_includes_damping_state(void)
{
    ric_stereo_reverb_t r;
    int16_t in[2] = {0, 0}, out[2] = {0, 0};
    ric_stereo_reverb_init(&r);

    /* The filter state may still feed future delay writes after the ring
     * samples themselves have dropped below the loud-sample threshold. */
    r.damp_0 = 9;
    assert(ric_stereo_reverb_process(&r, in, out, 0u) == 0);
    assert(ric_stereo_reverb_tail_active(&r));

    r.damp_0 = 8;
    assert(ric_stereo_reverb_process(&r, in, out, 0u) == 0);
    assert(!ric_stereo_reverb_tail_active(&r));
}

static void test_clear_and_validation(void)
{
    ric_stereo_reverb_t r;
    int16_t in[2] = {20000, -20000}, out[2] = {};
    ric_stereo_reverb_init(&r);
    assert(ric_stereo_reverb_set_params(&r, 32113u, 0u, 0u, 0u) == -1);
    assert(ric_stereo_reverb_set_params(&r, 20000u, 0u, 0u, 2u) == -1);
    assert(ric_stereo_reverb_process(&r, in, out, 1u) == 0);
    assert(ric_stereo_reverb_tail_active(&r));
    ric_stereo_reverb_clear(&r);
    assert(ric_stereo_reverb_tail_active(&r));
    assert(ric_stereo_reverb_process(&r, in, out, 0u) == 0);
    assert(!ric_stereo_reverb_tail_active(&r));
}

int main(void)
{
    test_size_and_defaults();
    test_silent_idle_sleeps_and_wakes();
    test_dry_and_bypass_keep_tails();
    test_stereo_decay_is_bounded();
    test_zero_wet_mix_is_bit_exact_dry();
    test_fragmented_blocks_match_whole_block();
    test_tail_activity_includes_damping_state();
    test_clear_and_validation();
    return 0;
}
