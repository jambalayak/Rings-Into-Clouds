/* SPDX-License-Identifier: GPL-3.0-only
 * Rings OUT/AUX stereo mix policy. Inputs use the existing part-buffer scale.
 */
#ifndef RIC_RINGS_STEREO_MIX_H
#define RIC_RINGS_STEREO_MIX_H

#include <stdint.h>
#include "rings_buffer_ranges.h"

static inline int32_t ric_rings_mix_saturate_i32(int64_t value)
{
    if (value > INT32_MAX) return INT32_MAX;
    if (value < INT32_MIN) return INT32_MIN;
    return (int32_t)value;
}

/* Add independent Rings OUT/AUX signals to the stereo accumulator.
 * LEVEL is the firmware Q12 part level; PAN follows the legacy balance law:
 * positive values attenuate left, negative values attenuate right.
 * The legacy mono DIST/INSERT stages are intentionally not called here.
 * Returns the largest absolute post-level channel sample for the part meter.
 */
static inline int32_t ric_rings_mix_stereo(
    int32_t *mix_l, int32_t *mix_r,
    const int32_t *rings_out, const int32_t *rings_aux,
    uint32_t frames, int32_t level_q12, int32_t pan, uint32_t muted)
{
    uint32_t i;
    int32_t gl, gr, peak = 0;
    const void *ranges[4];
    uint32_t a, b;
    size_t bytes;
    if (!mix_l || !mix_r || !rings_out || !rings_aux ||
        frames > UINT32_MAX / sizeof(int32_t)) return -1;
    bytes = (size_t)frames * sizeof(int32_t);
    ranges[0]=mix_l; ranges[1]=mix_r; ranges[2]=rings_out; ranges[3]=rings_aux;
    for (a=0u;a<4u;++a) for (b=a+1u;b<4u;++b)
        if (ric_rings_buffer_ranges_overlap(ranges[a],bytes,ranges[b],bytes)) return -1;
    if (pan < -64) pan = -64;
    if (pan > 63) pan = 63;
    if (level_q12 < 0) level_q12 = 0;
    if (level_q12 > 4096) level_q12 = 4096;
    gl = 4096 - (pan > 0 ? pan * 64 : 0);
    gr = 4096 + (pan < 0 ? pan * 64 : 0);
    for (i = 0; i < frames; ++i) {
        int64_t l = muted ? 0 : (((int64_t)(rings_out[i] >> 2) * level_q12) >> 10);
        int64_t r = muted ? 0 : (((int64_t)(rings_aux[i] >> 2) * level_q12) >> 10);
        int64_t al = l < 0 ? -l : l;
        int64_t ar = r < 0 ? -r : r;
        if (al > peak) peak = ric_rings_mix_saturate_i32(al);
        if (ar > peak) peak = ric_rings_mix_saturate_i32(ar);
        mix_l[i] = ric_rings_mix_saturate_i32((int64_t)mix_l[i] + ((l * gl) >> 12));
        mix_r[i] = ric_rings_mix_saturate_i32((int64_t)mix_r[i] + ((r * gr) >> 12));
    }
    return peak;
}

#endif
