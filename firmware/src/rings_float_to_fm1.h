/* SPDX-License-Identifier: GPL-3.0-only
 * Float Rings output to the native FM-1 part-buffer level.
 */
#ifndef RIC_RINGS_FLOAT_TO_FM1_H
#define RIC_RINGS_FLOAT_TO_FM1_H

#include <stdint.h>

/* Native Felucca voice convention: a full-scale Q15 oscillator contributes
 * VOICE_FS (24000) integer units. Keep OUT and AUX separate and convert each
 * independently. Return 1 on success; reject non-finite or int32-overflowing
 * input so a caller can fail/reset rather than feed undefined integer data.
 */
#define RIC_RINGS_FLOAT_TO_FM1_SCALE 24000.0f

static inline int ric_rings_float_to_fm1(float sample, int32_t *result)
{
    float scaled;
    if (!result || sample != sample ||
        sample > 3.402823466e+38F || sample < -3.402823466e+38F)
        return 0;
    scaled = sample * RIC_RINGS_FLOAT_TO_FM1_SCALE;
    /* Leave margin below INT32_MAX because float cannot represent every
     * integer near that limit; this bound keeps the conversion defined. */
    if (scaled > 2147483000.0f || scaled < -2147483000.0f)
        return 0;
    *result = (int32_t)(scaled >= 0.0f ? scaled + 0.5f : scaled - 0.5f);
    return 1;
}

#endif
