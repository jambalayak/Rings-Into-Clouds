/* SPDX-License-Identifier: GPL-3.0-only
 * Validated float OUT/AUX to native FM-1 stereo mix hand-off.
 */
#ifndef RIC_RINGS_STEREO_RENDER_H
#define RIC_RINGS_STEREO_RENDER_H

#include <stdint.h>
#include "rings_float_to_fm1.h"
#include "rings_stereo_mix.h"
#include "rings_buffer_ranges.h"

/* Convert both Rings channels completely before touching the mix accumulators.
 * Caller owns the converted scratch buffers; OUT and AUX remain independent.
 * Returns the largest post-level channel peak, or -1 without changing the mix.
 */
static inline int32_t ric_rings_render_mix_stereo(
    int32_t *mix_l, int32_t *mix_r,
    const float *rings_out, const float *rings_aux,
    int32_t *converted_out, int32_t *converted_aux,
    uint32_t frames, int32_t level_q12, int32_t pan, uint32_t muted)
{
    uint32_t i, a, b;
    const void *ranges[6];
    size_t bytes[6];
    if (!mix_l || !mix_r || !rings_out || !rings_aux || !converted_out || !converted_aux ||
        (size_t)frames > SIZE_MAX / sizeof(int32_t) ||
        (size_t)frames > SIZE_MAX / sizeof(float)) return -1;
    ranges[0]=mix_l; ranges[1]=mix_r; ranges[2]=rings_out;
    ranges[3]=rings_aux; ranges[4]=converted_out; ranges[5]=converted_aux;
    bytes[0]=bytes[1]=bytes[4]=bytes[5]=(size_t)frames*sizeof(int32_t);
    bytes[2]=bytes[3]=(size_t)frames*sizeof(float);
    for(a=0u;a<6u;++a) for(b=a+1u;b<6u;++b)
        if(ric_rings_buffer_ranges_overlap(ranges[a],bytes[a],ranges[b],bytes[b])) return -1;
    for (i = 0; i < frames; ++i) {
        if (!ric_rings_float_to_fm1(rings_out[i], &converted_out[i]) ||
            !ric_rings_float_to_fm1(rings_aux[i], &converted_aux[i]))
            return -1;
    }
    return ric_rings_mix_stereo(mix_l, mix_r, converted_out, converted_aux,
                                frames, level_q12, pan, muted);
}

#endif
