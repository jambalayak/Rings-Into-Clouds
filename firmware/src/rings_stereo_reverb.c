/* SPDX-License-Identifier: GPL-3.0-only
 * Small fixed-point stereo four-line feedback-delay-network reverb.
 */
#include "rings_stereo_reverb.h"

static const uint32_t kLength[RIC_REVERB_LINE_COUNT] = {701u, 809u, 907u, 997u};

static int32_t ric_reverb_mul_q15(int32_t a, uint32_t b)
{
    return (int32_t)(((int64_t)a * (int64_t)b) >> 15);
}

static int16_t ric_reverb_sat16(int32_t x)
{
    if (x > 32767) return 32767;
    if (x < -32768) return -32768;
    return (int16_t)x;
}

static int32_t ric_reverb_half_sum(int32_t a, int32_t b)
{
    return (a + b) / 2;
}

void ric_stereo_reverb_clear(ric_stereo_reverb_t *s)
{
    uint32_t i;
    if (!s) return;
    for (i = 0; i < 701u; ++i) s->delay_0[i] = 0;
    for (i = 0; i < 809u; ++i) s->delay_1[i] = 0;
    for (i = 0; i < 907u; ++i) s->delay_2[i] = 0;
    for (i = 0; i < 997u; ++i) s->delay_3[i] = 0;
    s->write_0 = s->write_1 = s->write_2 = s->write_3 = 0u;
    s->damp_0 = s->damp_1 = s->damp_2 = s->damp_3 = 0;
}

void ric_stereo_reverb_init(ric_stereo_reverb_t *s)
{
    if (!s) return;
    ric_stereo_reverb_clear(s);
    s->feedback_q15 = 24576u;
    s->damping_q15 = 12000u;
    s->mix_q15 = 8192u;
    s->bypass = 0u;
    s->initialised = 1u;
}

int32_t ric_stereo_reverb_set_params(ric_stereo_reverb_t *s,
                                    uint16_t feedback_q15,
                                    uint16_t damping_q15,
                                    uint16_t mix_q15,
                                    uint32_t bypass)
{
    if (!s || !s->initialised ||
        feedback_q15 > RIC_REVERB_MAX_FEEDBACK_Q15 ||
        damping_q15 > 32767u || mix_q15 > 32767u || bypass > 1u)
        return -1;
    s->feedback_q15 = feedback_q15;
    s->damping_q15 = damping_q15;
    s->mix_q15 = mix_q15;
    s->bypass = (uint8_t)bypass;
    return 0;
}

int32_t ric_stereo_reverb_process(ric_stereo_reverb_t *s,
                                  const int16_t *input,
                                  int16_t *output,
                                  uint32_t frames)
{
    uint32_t n;
    if (!s || !s->initialised || !input || !output ||
        frames > UINT32_MAX / (2u * sizeof(int16_t)))
        return -1;

    for (n = 0u; n < frames; ++n) {
        const int32_t in_l = input[2u * n];
        const int32_t in_r = input[2u * n + 1u];
        const int32_t d0 = s->delay_0[s->write_0];
        const int32_t d1 = s->delay_1[s->write_1];
        const int32_t d2 = s->delay_2[s->write_2];
        const int32_t d3 = s->delay_3[s->write_3];
        const int32_t h0 = ric_reverb_half_sum(ric_reverb_half_sum(d0, d1),
                                               ric_reverb_half_sum(d2, d3));
        const int32_t h1 = ric_reverb_half_sum(ric_reverb_half_sum(d0, -d1),
                                               ric_reverb_half_sum(d2, -d3));
        const int32_t h2 = ric_reverb_half_sum(ric_reverb_half_sum(d0, d1),
                                               ric_reverb_half_sum(-d2, -d3));
        const int32_t h3 = ric_reverb_half_sum(ric_reverb_half_sum(d0, -d1),
                                               ric_reverb_half_sum(-d2, d3));
        const int32_t damp_step = 32768 - (int32_t)s->damping_q15;
        int32_t wet_l = ric_reverb_half_sum(d0, d2);
        int32_t wet_r = ric_reverb_half_sum(d1, d3);
        int32_t y_l, y_r;
        int32_t f0, f1, f2, f3;

        s->damp_0 += ric_reverb_mul_q15(h0 - s->damp_0, (uint32_t)damp_step);
        s->damp_1 += ric_reverb_mul_q15(h1 - s->damp_1, (uint32_t)damp_step);
        s->damp_2 += ric_reverb_mul_q15(h2 - s->damp_2, (uint32_t)damp_step);
        s->damp_3 += ric_reverb_mul_q15(h3 - s->damp_3, (uint32_t)damp_step);

        f0 = ric_reverb_mul_q15(s->damp_0, s->feedback_q15);
        f1 = ric_reverb_mul_q15(s->damp_1, s->feedback_q15);
        f2 = ric_reverb_mul_q15(s->damp_2, s->feedback_q15);
        f3 = ric_reverb_mul_q15(s->damp_3, s->feedback_q15);

        /* Orthogonal Hadamard feedback matrix, with stereo input injection. */
        s->delay_0[s->write_0] = ric_reverb_sat16((in_l / 2) + f0);
        s->delay_1[s->write_1] = ric_reverb_sat16((in_r / 2) + f1);
        s->delay_2[s->write_2] = ric_reverb_sat16((-in_l / 2) + f2);
        s->delay_3[s->write_3] = ric_reverb_sat16((-in_r / 2) + f3);

        if (++s->write_0 == kLength[0]) s->write_0 = 0u;
        if (++s->write_1 == kLength[1]) s->write_1 = 0u;
        if (++s->write_2 == kLength[2]) s->write_2 = 0u;
        if (++s->write_3 == kLength[3]) s->write_3 = 0u;

        y_l = s->bypass ? in_l :
            ric_reverb_mul_q15(in_l, 32767u - s->mix_q15) +
            ric_reverb_mul_q15(wet_l, s->mix_q15);
        y_r = s->bypass ? in_r :
            ric_reverb_mul_q15(in_r, 32767u - s->mix_q15) +
            ric_reverb_mul_q15(wet_r, s->mix_q15);
        output[2u * n] = ric_reverb_sat16(y_l);
        output[2u * n + 1u] = ric_reverb_sat16(y_r);
    }
    return 0;
}

uint32_t ric_stereo_reverb_tail_active(const ric_stereo_reverb_t *s)
{
    uint32_t i;
    if (!s || !s->initialised) return 0u;
    for (i = 0; i < 701u; ++i) if (s->delay_0[i] > 8 || s->delay_0[i] < -8) return 1u;
    for (i = 0; i < 809u; ++i) if (s->delay_1[i] > 8 || s->delay_1[i] < -8) return 1u;
    for (i = 0; i < 907u; ++i) if (s->delay_2[i] > 8 || s->delay_2[i] < -8) return 1u;
    for (i = 0; i < 997u; ++i) if (s->delay_3[i] > 8 || s->delay_3[i] < -8) return 1u;
    return 0u;
}
