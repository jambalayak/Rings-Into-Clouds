/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Rings Into Clouds contributors.
 *
 * Compact fixed-point stereo feedback-delay-network reverb.
 * State is caller-owned and statically allocatable; no heap or locks.
 */
#ifndef RIC_MASTER_REVERB_H
#define RIC_MASTER_REVERB_H

#include <stdint.h>
#include <stddef.h>

#define RIC_REVERB_LINE_COUNT 4u
#define RIC_REVERB_MAX_LINE 1091u
#define RIC_REVERB_STATE_BYTES (RIC_REVERB_LINE_COUNT * RIC_REVERB_MAX_LINE * sizeof(int16_t))

typedef struct {
    int16_t delay[RIC_REVERB_LINE_COUNT][RIC_REVERB_MAX_LINE];
    int32_t damp_state[RIC_REVERB_LINE_COUNT];
    uint16_t write_pos[RIC_REVERB_LINE_COUNT];
    uint16_t line_len[RIC_REVERB_LINE_COUNT];
    uint16_t decay_q15;
    uint16_t damping_q15;
    uint16_t size_q15;
    uint16_t mix_q15;
} ric_master_reverb_t;

static const uint16_t ric_reverb_base_lengths[RIC_REVERB_LINE_COUNT] = {
    733u, 887u, 997u, 1091u
};

static inline int16_t ric_reverb_sat16(int32_t x)
{
    return (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
}

static inline int32_t ric_reverb_mul_q15(int32_t x, uint16_t q)
{
    return (x * (int32_t)q) >> 15;
}

static inline void ric_master_reverb_clear(ric_master_reverb_t *r)
{
    if (!r) return;
    for (uint32_t i = 0; i < RIC_REVERB_LINE_COUNT; ++i) {
        for (uint32_t j = 0; j < RIC_REVERB_MAX_LINE; ++j)
            r->delay[i][j] = 0;
        r->damp_state[i] = 0;
        r->write_pos[i] = 0;
    }
}

static inline void ric_master_reverb_init(ric_master_reverb_t *r)
{
    if (!r) return;
    ric_master_reverb_clear(r);
    r->decay_q15 = 29491u;  /* 0.90 */
    r->damping_q15 = 8192u; /* moderate high-frequency damping */
    r->size_q15 = 32768u;
    r->mix_q15 = 8192u;     /* 25% wet */
    for (uint32_t i = 0; i < RIC_REVERB_LINE_COUNT; ++i)
        r->line_len[i] = ric_reverb_base_lengths[i];
}

static inline void ric_master_reverb_set_params(ric_master_reverb_t *r,
                                                 uint16_t decay_q15,
                                                 uint16_t damping_q15,
                                                 uint16_t size_q15,
                                                 uint16_t mix_q15)
{
    if (!r) return;
    if (decay_q15 > 32112u) decay_q15 = 32112u; /* keep feedback below 0.981 */
    if (damping_q15 > 30000u) damping_q15 = 30000u;
    if (size_q15 < 16384u) size_q15 = 16384u;
    if (size_q15 > 32768u) size_q15 = 32768u;
    if (mix_q15 > 32768u) mix_q15 = 32768u;
    r->decay_q15 = decay_q15;
    r->damping_q15 = damping_q15;
    r->size_q15 = size_q15;
    r->mix_q15 = mix_q15;
    for (uint32_t i = 0; i < RIC_REVERB_LINE_COUNT; ++i) {
        uint32_t len = ((uint32_t)ric_reverb_base_lengths[i] * size_q15) >> 15;
        r->line_len[i] = (uint16_t)(len ? len : 1u);
        if (r->write_pos[i] >= r->line_len[i])
            r->write_pos[i] = 0;
    }
}

/* Stereo FDN with an orthogonal four-way Hadamard feedback matrix. Bypass
 * stops new excitation but deliberately leaves the wet return running. */
static inline void ric_master_reverb_process(ric_master_reverb_t *r,
                                              const int16_t *in_lr,
                                              int16_t *out_lr,
                                              size_t frames,
                                              int bypass)
{
    if (!r || !in_lr || !out_lr) return;
    for (size_t n = 0; n < frames; ++n) {
        int32_t l = in_lr[2u * n], rr = in_lr[2u * n + 1u];
        int32_t d[4], f[4], inj[4], wet_l, wet_r;
        for (uint32_t i = 0; i < 4u; ++i)
            d[i] = r->delay[i][r->write_pos[i]];
        f[0] = (d[0] + d[1] + d[2] + d[3]) >> 1;
        f[1] = (d[0] - d[1] + d[2] - d[3]) >> 1;
        f[2] = (d[0] + d[1] - d[2] - d[3]) >> 1;
        f[3] = (d[0] - d[1] - d[2] + d[3]) >> 1;
        inj[0] = (l + rr) >> 2;
        inj[1] = (l - rr) >> 2;
        inj[2] = (l + rr) >> 2;
        inj[3] = (rr - l) >> 2;
        for (uint32_t i = 0; i < 4u; ++i) {
            int32_t target = ric_reverb_mul_q15(f[i], r->decay_q15);
            int32_t alpha = 32768 - r->damping_q15;
            r->damp_state[i] += (int32_t)(((int64_t)(target - r->damp_state[i]) * alpha) >> 15);
            int32_t v = bypass ? 0 : inj[i];
            r->delay[i][r->write_pos[i]] =
                ric_reverb_sat16(v + r->damp_state[i]);
            if (++r->write_pos[i] >= r->line_len[i])
                r->write_pos[i] = 0;
        }
        wet_l = (d[0] - d[1] + d[2] - d[3]) >> 1;
        wet_r = (d[0] + d[1] - d[2] - d[3]) >> 1;
        int32_t wet_gain = r->mix_q15;
        int32_t dry_gain = 32768 - wet_gain;
        out_lr[2u * n] = ric_reverb_sat16(
            ((int64_t)l * dry_gain + (int64_t)wet_l * wet_gain) >> 15);
        out_lr[2u * n + 1u] = ric_reverb_sat16(
            ((int64_t)rr * dry_gain + (int64_t)wet_r * wet_gain) >> 15);
    }
}

#endif /* RIC_MASTER_REVERB_H */
