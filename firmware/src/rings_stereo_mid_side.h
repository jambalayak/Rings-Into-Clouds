/* SPDX-License-Identifier: GPL-3.0-only
 * Checked mid/side staging for native Rings OUT/AUX stereo.
 */
#ifndef RIC_RINGS_STEREO_MID_SIDE_H
#define RIC_RINGS_STEREO_MID_SIDE_H

#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include "rings_buffer_ranges.h"

/* OUT/AUX are the completed L/R pair. Build widened sum/difference buffers
 * before any mono insert is run. Both destination buffers are written only
 * after the complete block has passed overflow and alias validation.
 */
static inline int ric_rings_stereo_mid_side_split(
    const int32_t *out, const int32_t *aux,
    int32_t *mid, int32_t *side, uint32_t frames)
{
    uint32_t i, a, b;
    const void *ranges[4];
    size_t bytes;
    if (!out || !aux || !mid || !side ||
        frames > UINT32_MAX / sizeof(int32_t)) return 0;
    bytes = (size_t)frames * sizeof(int32_t);
    ranges[0] = out; ranges[1] = aux; ranges[2] = mid; ranges[3] = side;
    for (a = 0u; a < 4u; ++a)
        for (b = a + 1u; b < 4u; ++b)
            if (ric_rings_buffer_ranges_overlap(ranges[a], bytes, ranges[b], bytes))
                return 0;
    for (i = 0u; i < frames; ++i) {
        int64_t m = (int64_t)out[i] + (int64_t)aux[i];
        int64_t s = (int64_t)out[i] - (int64_t)aux[i];
        if (m > INT32_MAX || m < INT32_MIN ||
            s > INT32_MAX || s < INT32_MIN) return 0;
    }
    for (i = 0u; i < frames; ++i) {
        mid[i] = (int32_t)((int64_t)out[i] + (int64_t)aux[i]);
        side[i] = (int32_t)((int64_t)out[i] - (int64_t)aux[i]);
    }
    return 1;
}

/* Reconstruct the stereo pair after mono processing of MID and optional
 * identical gain processing of SIDE. Division is exact for an untouched
 * split because sum and difference have matching parity.
 */
static inline int ric_rings_stereo_mid_side_reconstruct(
    const int32_t *mid, const int32_t *side,
    int32_t *out, int32_t *aux, uint32_t frames)
{
    uint32_t i, a, b;
    const void *ranges[4];
    size_t bytes;
    if (!mid || !side || !out || !aux ||
        frames > UINT32_MAX / sizeof(int32_t)) return 0;
    bytes = (size_t)frames * sizeof(int32_t);
    ranges[0] = mid; ranges[1] = side; ranges[2] = out; ranges[3] = aux;
    for (a = 0u; a < 4u; ++a)
        for (b = a + 1u; b < 4u; ++b)
            if (ric_rings_buffer_ranges_overlap(ranges[a], bytes, ranges[b], bytes))
                return 0;
    for (i = 0u; i < frames; ++i) {
        int64_t l = (int64_t)mid[i] + (int64_t)side[i];
        int64_t r = (int64_t)mid[i] - (int64_t)side[i];
        out[i] = (int32_t)(l / 2);
        aux[i] = (int32_t)(r / 2);
    }
    return 1;
}


/* Optional mono insert and stereo-pair stages. The mono callback receives
 * MID only (DIST/INSERT); the pair callback receives MID and SIDE (shared
 * ramped mute). The order is fixed and the reconstructed OUT/AUX pair is
 * written only after both stages have completed.
 */
typedef void (*ric_rings_mid_stage_fn)(void *context, int32_t *mid,
                                      uint32_t frames);
typedef void (*ric_rings_mid_side_stage_fn)(void *context, int32_t *mid,
                                            int32_t *side, uint32_t frames);

static inline int ric_rings_stereo_mid_side_process(
    const int32_t *out, const int32_t *aux,
    int32_t *mid, int32_t *side,
    uint32_t frames,
    ric_rings_mid_stage_fn mono_insert,
    ric_rings_mid_side_stage_fn shared_mute,
    void *context)
{
    if (!ric_rings_stereo_mid_side_split(out, aux, mid, side, frames))
        return 0;
    if (mono_insert)
        mono_insert(context, mid, frames);
    if (shared_mute)
        shared_mute(context, mid, side, frames);
    return ric_rings_stereo_mid_side_reconstruct(mid, side, (int32_t *)out,
                                                  (int32_t *)aux, frames);
}


#endif
