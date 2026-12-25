/* SPDX-License-Identifier: GPL-3.0-only
 * Small fixed-point stereo four-line feedback-delay-network reverb.
 */
#include "rings_stereo_reverb.h"

static const uint32_t kLength[RIC_REVERB_LINE_COUNT] = {701u, 809u, 907u, 997u};

static int32_t ric_reverb_mul_q15(int32_t a, uint32_t b)
{
    /* Split before multiplying: the remainder product fits signed 32-bit even
     * for the largest damping delta, avoiding software 64-bit multiplies. */
    const int32_t whole = a / 32768;
    const int32_t remainder = a - whole * 32768;
    return whole * (int32_t)b + (remainder * (int32_t)b) / 32768;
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

static void ric_reverb_clear_now(ric_stereo_reverb_t *s)
{
    uint32_t i;
    for (i = 0; i < 701u; ++i) s->delay_0[i] = 0;
    for (i = 0; i < 809u; ++i) s->delay_1[i] = 0;
    for (i = 0; i < 907u; ++i) s->delay_2[i] = 0;
    for (i = 0; i < 997u; ++i) s->delay_3[i] = 0;
    s->write_0 = s->write_1 = s->write_2 = s->write_3 = 0u;
    s->damp_0 = s->damp_1 = s->damp_2 = s->damp_3 = 0;
    s->loud_count_0 = s->loud_count_1 = s->loud_count_2 = s->loud_count_3 = 0u;
    __atomic_store_n(&s->tail_active, 0u, __ATOMIC_RELEASE);
    s->sleeping = 1u;
}

void ric_stereo_reverb_clear(ric_stereo_reverb_t *s)
{
    if (!s) return;
    if (!s->initialised) {
        ric_reverb_clear_now(s);
        return;
    }
    __atomic_store_n(&s->clear_request, 1u, __ATOMIC_RELEASE);
}

static uint32_t ric_reverb_loud(int32_t x)
{
    return x > 8 || x < -8;
}

static void ric_reverb_apply_params(ric_stereo_reverb_t *s)
{
    uint32_t before = __atomic_load_n(&s->param_seq, __ATOMIC_ACQUIRE);
    uint32_t feedback, damping, mix, bypass, after;
    if (before & 1u) return;
    feedback = __atomic_load_n(&s->pending_feedback_q15, __ATOMIC_RELAXED);
    damping = __atomic_load_n(&s->pending_damping_q15, __ATOMIC_RELAXED);
    mix = __atomic_load_n(&s->pending_mix_q15, __ATOMIC_RELAXED);
    bypass = __atomic_load_n(&s->pending_bypass, __ATOMIC_RELAXED);
    after = __atomic_load_n(&s->param_seq, __ATOMIC_ACQUIRE);
    if (before != after || (after & 1u)) return;
    s->feedback_q15 = (uint16_t)feedback;
    s->damping_q15 = (uint16_t)damping;
    s->mix_q15 = (uint16_t)mix;
    s->bypass = (uint8_t)bypass;
}

void ric_stereo_reverb_init(ric_stereo_reverb_t *s)
{
    if (!s) return;
    s->initialised = 0u;
    ric_reverb_clear_now(s);
    s->feedback_q15 = 24576u;
    s->damping_q15 = 12000u;
    s->mix_q15 = 8192u;
    s->bypass = 0u;
    s->pending_feedback_q15 = s->feedback_q15;
    s->pending_damping_q15 = s->damping_q15;
    s->pending_mix_q15 = s->mix_q15;
    s->pending_bypass = 0u;
    s->param_seq = 0u;
    s->clear_request = 0u;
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
    uint32_t seq = __atomic_load_n(&s->param_seq, __ATOMIC_RELAXED);
    if (seq & 1u) ++seq;
    __atomic_store_n(&s->param_seq, seq + 1u, __ATOMIC_RELEASE);
    __atomic_store_n(&s->pending_feedback_q15, feedback_q15, __ATOMIC_RELAXED);
    __atomic_store_n(&s->pending_damping_q15, damping_q15, __ATOMIC_RELAXED);
    __atomic_store_n(&s->pending_mix_q15, mix_q15, __ATOMIC_RELAXED);
    __atomic_store_n(&s->pending_bypass, bypass, __ATOMIC_RELAXED);
    __atomic_store_n(&s->param_seq, seq + 2u, __ATOMIC_RELEASE);
    return 0;
}

static int32_t ric_stereo_reverb_process_impl(ric_stereo_reverb_t *s,
                                  const int16_t *input,
                                  int16_t *output,
                                  uint32_t frames, uint32_t wet_only)
{
    uint32_t n;
    if (!s || !s->initialised || !input || !output ||
        frames > UINT32_MAX / (2u * sizeof(int16_t)))
        return -1;
    if (input != output && frames) {
        uintptr_t in_begin = (uintptr_t)input;
        uintptr_t out_begin = (uintptr_t)output;
        uintptr_t bytes = (uintptr_t)frames * 2u * sizeof(int16_t);
        if (in_begin > UINTPTR_MAX - bytes || out_begin > UINTPTR_MAX - bytes)
            return -1;
        if (in_begin < out_begin + bytes && out_begin < in_begin + bytes)
            return -1;
    }
    ric_reverb_apply_params(s);
    if (__atomic_exchange_n(&s->clear_request, 0u, __ATOMIC_ACQ_REL))
        ric_reverb_clear_now(s);

    /* The tail tracker already defines the inaudible boundary. Once the
     * network is quiet, silent blocks need not advance four delay lines. */
    if (frames && s->sleeping) {
        uint32_t sample;
        for (sample = 0u; sample < 2u * frames; ++sample)
            if (input[sample] != 0) break;
        if (sample == 2u * frames) {
            if (input != output)
                for (sample = 0u; sample < 2u * frames; ++sample)
                    output[sample] = 0;
            return 0;
        }
        s->sleeping = 0u;
    }

    for (n = 0u; n < frames; ++n) {
        const int32_t in_l = input[2u * n];
        const int32_t in_r = input[2u * n + 1u];
        const int32_t d0 = s->delay_0[s->write_0];
        const int32_t d1 = s->delay_1[s->write_1];
        const int32_t d2 = s->delay_2[s->write_2];
        const int32_t d3 = s->delay_3[s->write_3];
        const int32_t h0 = (d0 + d1 + d2 + d3) / 2;
        const int32_t h1 = (d0 - d1 + d2 - d3) / 2;
        const int32_t h2 = (d0 + d1 - d2 - d3) / 2;
        const int32_t h3 = (d0 - d1 - d2 + d3) / 2;
        const int32_t damp_step = 32768 - (int32_t)s->damping_q15;
        int32_t wet_l = ric_reverb_half_sum(d0, d2);
        int32_t wet_r = ric_reverb_half_sum(d1, d3);
        int32_t y_l, y_r;
        int32_t f0, f1, f2, f3;
        int16_t w0, w1, w2, w3;

        if (ric_reverb_loud(d0)) --s->loud_count_0;
        if (ric_reverb_loud(d1)) --s->loud_count_1;
        if (ric_reverb_loud(d2)) --s->loud_count_2;
        if (ric_reverb_loud(d3)) --s->loud_count_3;

        s->damp_0 += ric_reverb_mul_q15(h0 - s->damp_0, (uint32_t)damp_step);
        s->damp_1 += ric_reverb_mul_q15(h1 - s->damp_1, (uint32_t)damp_step);
        s->damp_2 += ric_reverb_mul_q15(h2 - s->damp_2, (uint32_t)damp_step);
        s->damp_3 += ric_reverb_mul_q15(h3 - s->damp_3, (uint32_t)damp_step);

        f0 = ric_reverb_mul_q15(s->damp_0, s->feedback_q15);
        f1 = ric_reverb_mul_q15(s->damp_1, s->feedback_q15);
        f2 = ric_reverb_mul_q15(s->damp_2, s->feedback_q15);
        f3 = ric_reverb_mul_q15(s->damp_3, s->feedback_q15);

        /* Orthogonal Hadamard feedback matrix, with stereo input injection. */
        w0 = ric_reverb_sat16((in_l / 2) + f0);
        w1 = ric_reverb_sat16((in_r / 2) + f1);
        w2 = ric_reverb_sat16((-in_l / 2) + f2);
        w3 = ric_reverb_sat16((-in_r / 2) + f3);
        s->delay_0[s->write_0] = w0;
        s->delay_1[s->write_1] = w1;
        s->delay_2[s->write_2] = w2;
        s->delay_3[s->write_3] = w3;
        if (ric_reverb_loud(w0)) ++s->loud_count_0;
        if (ric_reverb_loud(w1)) ++s->loud_count_1;
        if (ric_reverb_loud(w2)) ++s->loud_count_2;
        if (ric_reverb_loud(w3)) ++s->loud_count_3;

        if (++s->write_0 == kLength[0]) s->write_0 = 0u;
        if (++s->write_1 == kLength[1]) s->write_1 = 0u;
        if (++s->write_2 == kLength[2]) s->write_2 = 0u;
        if (++s->write_3 == kLength[3]) s->write_3 = 0u;

        y_l = s->bypass ? in_l :
            ric_reverb_mul_q15(in_l, 32768u - s->mix_q15) +
            ric_reverb_mul_q15(wet_l, s->mix_q15);
        y_r = s->bypass ? in_r :
            ric_reverb_mul_q15(in_r, 32768u - s->mix_q15) +
            ric_reverb_mul_q15(wet_r, s->mix_q15);
        if (wet_only) {
            y_l = s->bypass ? 0 : ric_reverb_mul_q15(wet_l, s->mix_q15);
            y_r = s->bypass ? 0 : ric_reverb_mul_q15(wet_r, s->mix_q15);
        }
        output[2u * n] = ric_reverb_sat16(y_l);
        output[2u * n + 1u] = ric_reverb_sat16(y_r);
    }
    /* The damping filters can retain energy after every delay-line
     * sample has fallen below the ring-buffer threshold. Keep reporting the
     * tail until those states are quiet too, or the mixer may gate it early. */
    {
        const uint32_t active =
            (s->loud_count_0 || s->loud_count_1 || s->loud_count_2 || s->loud_count_3 ||
             ric_reverb_loud(s->damp_0) || ric_reverb_loud(s->damp_1) ||
             ric_reverb_loud(s->damp_2) || ric_reverb_loud(s->damp_3)) ? 1u : 0u;
        __atomic_store_n(&s->tail_active, active, __ATOMIC_RELEASE);
        s->sleeping = active ? 0u : 1u;
    }
    return 0;
}

int32_t ric_stereo_reverb_process(ric_stereo_reverb_t *s,
                                  const int16_t *input,
                                  int16_t *output,
                                  uint32_t frames)
{
    return ric_stereo_reverb_process_impl(s, input, output, frames, 0u);
}

/* Shared send-bus return: never include the send input in the output. */
int32_t ric_stereo_reverb_process_wet(ric_stereo_reverb_t *s,
                                     const int16_t *input,
                                     int16_t *output,
                                     uint32_t frames)
{
    return ric_stereo_reverb_process_impl(s, input, output, frames, 1u);
}

uint32_t ric_stereo_reverb_tail_active(const ric_stereo_reverb_t *s)
{
    if (!s || !s->initialised) return 0u;
    return __atomic_load_n(&s->tail_active, __ATOMIC_ACQUIRE);
}
