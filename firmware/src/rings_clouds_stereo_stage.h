/* SPDX-License-Identifier: GPL-3.0-only
 * Disabled-gate Rings-only stereo-to-Clouds staging prototype.
 *
 * The caller must invoke this while the Rings contribution is isolated from
 * the Drum accumulator. The 32-frame Q15 scratch is supplied by the already
 * transitioned owner-stream workspace; this helper allocates no storage.
 */
#ifndef RIC_RINGS_CLOUDS_STEREO_STAGE_H
#define RIC_RINGS_CLOUDS_STEREO_STAGE_H

#include <stdint.h>
#include "rings_clouds_abi.h"
#include "rings_buffer_ranges.h"

typedef void (*ric_clouds_stereo_stage_process_fn)(
    ric_stereo_q15_buffer_t*, uint32_t, void*);

static inline int32_t ric_clouds_process_stereo_accum_prototype(
    int32_t* left, int32_t* right, uint32_t frames,
    ric_stereo_q15_buffer_t* scratch,
    ric_clouds_stereo_stage_process_fn process, void* context)
{
    uint32_t i;
    const uintptr_t audio_bytes = (uintptr_t)frames * sizeof(int32_t);
    if (!left || !right || !scratch || !process || !frames ||
        frames > RIC_CLOUDS_MAX_BLOCK_FRAMES ||
        ric_rings_buffer_ranges_overlap(left, audio_bytes, right, audio_bytes) ||
        ric_rings_buffer_ranges_overlap(left, audio_bytes, scratch, sizeof(*scratch)) ||
        ric_rings_buffer_ranges_overlap(right, audio_bytes, scratch, sizeof(*scratch)))
        return -1;

    for (i = 0u; i < frames; ++i) {
        int32_t l = left[i], r = right[i];
        if (l > 32767) l = 32767;
        if (l < -32768) l = -32768;
        if (r > 32767) r = 32767;
        if (r < -32768) r = -32768;
        scratch->samples[2u * i] = (int16_t)l;
        scratch->samples[2u * i + 1u] = (int16_t)r;
    }

    /* Clouds' void API is exact-in-place. Bypass/uninitialised early return
     * leaves this dry Q15 buffer intact, so unpacking remains deterministic. */
    process(scratch, frames, context);

    for (i = 0u; i < frames; ++i) {
        left[i] = scratch->samples[2u * i];
        right[i] = scratch->samples[2u * i + 1u];
    }
    return 0;
}

#endif
