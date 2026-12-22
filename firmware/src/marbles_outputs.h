/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: independent Marbles-style X/Y and trigger outputs.
 * Control-rate model only; deliberately not connected to Rings or audio DSP.
 */
#ifndef RIC_MARBLES_OUTPUTS_H
#define RIC_MARBLES_OUTPUTS_H
#include <stdint.h>
typedef struct {
    uint32_t rng[6];
    int16_t x[3], y, y_target;
    uint8_t t[3];
    uint16_t t_probability[2], spread, bias, y_slew;
} marbles_outputs_t;
static inline uint32_t marbles_outputs_random(marbles_outputs_t *m, uint32_t lane)
{
    uint32_t x = m->rng[lane] ? m->rng[lane] : (0x6D2B79F5u ^ (lane * 0x9E3779B9u));
    x ^= x << 13; x ^= x >> 17; x ^= x << 5; m->rng[lane] = x; return x;
}
static inline int16_t marbles_outputs_signed(uint32_t r) { return (int16_t)(r >> 16); }
static inline uint8_t marbles_outputs_coin(uint32_t r, uint16_t probability)
{
    uint16_t sample = (uint16_t)(r >> 16);
    if (!probability) return 0u;
    if (probability == 65535u) return 1u;
    return (uint8_t)(sample < probability);
}
static inline void marbles_outputs_init(marbles_outputs_t *m, uint32_t seed)
{
    uint32_t i;
    if (!m) return;
    for (i = 0; i < 6u; ++i) m->rng[i] = (seed ? seed : 0x52494331u) ^ (0x9E3779B9u * (i + 1u));
    for (i = 0; i < 3u; ++i) { m->x[i] = 0; m->t[i] = 0; }
    m->y = 0; m->y_target = 0;
    m->t_probability[0] = m->t_probability[1] = 32768u;
    m->spread = 65535u; m->bias = 32768u; m->y_slew = 8192u;
}
static inline void marbles_outputs_tick(marbles_outputs_t *m)
{
    uint32_t i, r, span, centre;
    if (!m) return;
    span = ((uint32_t)m->spread * 32767u + 32767u) / 65535u;
    centre = (uint32_t)m->bias;
    for (i = 0; i < 3u; ++i) {
        int32_t v = (int32_t)marbles_outputs_signed(marbles_outputs_random(m, i));
        int32_t shifted = (v * (int32_t)span) / 32768 + (int32_t)centre - 32768;
        if (shifted > 32767) shifted = 32767;
        if (shifted < -32768) shifted = -32768;
        m->x[i] = (int16_t)shifted;
    }
    m->y_target = marbles_outputs_signed(marbles_outputs_random(m, 3u));
    {
        int32_t delta = (int32_t)m->y_target - (int32_t)m->y;
        uint32_t magnitude = delta < 0 ? (uint32_t)(-delta) : (uint32_t)delta;
        /* The largest product is 65535 * 65535, which fits uint32_t.
         * Signed 32-bit multiplication here would overflow at high slew. */
        uint32_t step_magnitude = (magnitude * (uint32_t)m->y_slew) / 65535u;
        int32_t step = delta < 0 ? -(int32_t)step_magnitude : (int32_t)step_magnitude;
        if (!step && delta) step = delta > 0 ? 1 : -1;
        m->y = (int16_t)((int32_t)m->y + step);
    }
    r = marbles_outputs_random(m, 4u); m->t[0] = marbles_outputs_coin(r, m->t_probability[0]);
    m->t[1] = 1u; /* T2 is the master clock pulse. */
    r = marbles_outputs_random(m, 5u); m->t[2] = marbles_outputs_coin(r, m->t_probability[1]);
}
#endif
