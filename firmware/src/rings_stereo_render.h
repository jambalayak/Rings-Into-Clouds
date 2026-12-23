/* SPDX-License-Identifier: GPL-3.0-only
 * Validated float OUT/AUX to native FM-1 stereo mix hand-off.
 */
#ifndef RIC_RINGS_STEREO_RENDER_H
#define RIC_RINGS_STEREO_RENDER_H

#include <stdint.h>
#include "rings_float_to_fm1.h"
#include "rings_stereo_mix.h"
#include "rings_buffer_ranges.h"
#include "rings_stereo_mid_side.h"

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
        frames > UINT32_MAX / sizeof(int32_t) ||
        frames > UINT32_MAX / sizeof(float)) return -1;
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


/* Complete host-testable float OUT/AUX -> mid/side mono-insert/shared-mute
 * -> reconstructed stereo -> native level/pan path. The callbacks let the
 * mixer supply its existing track_dist/track_insert and perf_mute_sd state
 * without duplicating those stateful effects in this adapter.
 */
static inline int32_t ric_rings_render_mix_stereo_mid_side(
    int32_t *mix_l, int32_t *mix_r,
    const float *rings_out, const float *rings_aux,
    int32_t *converted_out, int32_t *converted_aux,
    int32_t *mid, int32_t *side,
    uint32_t frames, int32_t level_q12, int32_t pan,
    ric_rings_mid_stage_fn mono_insert,
    ric_rings_mid_side_stage_fn shared_mute,
    void *context)
{
    uint32_t i, a, b;
    const void *ranges[8];
    size_t bytes[8];
    if (!mix_l || !mix_r || !rings_out || !rings_aux ||
        !converted_out || !converted_aux || !mid || !side ||
        frames > UINT32_MAX / sizeof(int32_t) ||
        frames > UINT32_MAX / sizeof(float)) return -1;
    ranges[0]=mix_l; ranges[1]=mix_r; ranges[2]=rings_out; ranges[3]=rings_aux;
    ranges[4]=converted_out; ranges[5]=converted_aux; ranges[6]=mid; ranges[7]=side;
    bytes[0]=bytes[1]=bytes[4]=bytes[5]=bytes[6]=bytes[7]=(size_t)frames*sizeof(int32_t);
    bytes[2]=bytes[3]=(size_t)frames*sizeof(float);
    for (a=0u; a<8u; ++a)
        for (b=a+1u; b<8u; ++b)
            if (ric_rings_buffer_ranges_overlap(ranges[a],bytes[a],ranges[b],bytes[b]))
                return -1;
    for (i=0u; i<frames; ++i) {
        if (!ric_rings_float_to_fm1(rings_out[i], &converted_out[i]) ||
            !ric_rings_float_to_fm1(rings_aux[i], &converted_aux[i]))
            return -1;
    }
    if (!ric_rings_stereo_mid_side_process(converted_out, converted_aux,
                                            mid, side, frames,
                                            mono_insert, shared_mute, context))
        return -1;
    return ric_rings_mix_stereo(mix_l, mix_r, converted_out, converted_aux,
                                frames, level_q12, pan, 0u);
}



/* Compact variant: only MID and SIDE scratch are required. Float OUT/AUX are
 * converted directly into widened MID/SIDE; after the callbacks those same
 * two arrays are reconstructed in place as OUT/AUX for the native mixer.
 * This avoids two additional full-block int32 staging arrays.
 */
static inline int32_t ric_rings_render_mix_stereo_mid_side_compact(
    int32_t *mix_l, int32_t *mix_r,
    const float *rings_out, const float *rings_aux,
    int32_t *mid, int32_t *side,
    uint32_t frames, int32_t level_q12, int32_t pan,
    ric_rings_mid_stage_fn mono_insert,
    ric_rings_mid_side_stage_fn shared_mute,
    void *context)
{
    uint32_t i, a, b;
    const void *ranges[6];
    size_t bytes[6];
    if (!mix_l || !mix_r || !rings_out || !rings_aux || !mid || !side ||
        frames > UINT32_MAX / sizeof(int32_t) ||
        frames > UINT32_MAX / sizeof(float)) return -1;
    ranges[0]=mix_l; ranges[1]=mix_r; ranges[2]=rings_out; ranges[3]=rings_aux;
    ranges[4]=mid; ranges[5]=side;
    bytes[0]=bytes[1]=bytes[4]=bytes[5]=(size_t)frames*sizeof(int32_t);
    bytes[2]=bytes[3]=(size_t)frames*sizeof(float);
    for (a=0u; a<6u; ++a)
        for (b=a+1u; b<6u; ++b)
            if (ric_rings_buffer_ranges_overlap(ranges[a],bytes[a],ranges[b],bytes[b]))
                return -1;

    /* Validate the entire float block and widened split before scratch changes. */
    for (i=0u; i<frames; ++i) {
        int32_t out_sample, aux_sample;
        int64_t split_mid, split_side;
        if (!ric_rings_float_to_fm1(rings_out[i], &out_sample) ||
            !ric_rings_float_to_fm1(rings_aux[i], &aux_sample))
            return -1;
        split_mid = (int64_t)out_sample + aux_sample;
        split_side = (int64_t)out_sample - aux_sample;
        if (split_mid > INT32_MAX || split_mid < INT32_MIN ||
            split_side > INT32_MAX || split_side < INT32_MIN)
            return -1;
    }
    for (i=0u; i<frames; ++i) {
        int32_t out_sample, aux_sample;
        (void)ric_rings_float_to_fm1(rings_out[i], &out_sample);
        (void)ric_rings_float_to_fm1(rings_aux[i], &aux_sample);
        mid[i] = (int32_t)((int64_t)out_sample + aux_sample);
        side[i] = (int32_t)((int64_t)out_sample - aux_sample);
    }
    if (mono_insert)
        mono_insert(context, mid, frames);
    if (shared_mute)
        shared_mute(context, mid, side, frames);

    /* Reconstruct in place; the average of two int32 values is int32-safe. */
    for (i=0u; i<frames; ++i) {
        const int32_t m = mid[i], s = side[i];
        mid[i] = (int32_t)(((int64_t)m + s) / 2);
        side[i] = (int32_t)(((int64_t)m - s) / 2);
    }
    return ric_rings_mix_stereo(mix_l, mix_r, mid, side,
                                frames, level_q12, pan, 0u);
}



/* Typed Q15 staging for the FM-1's 32-frame stereo effect boundary.
 * The caller supplies a real int16_t array (not an int16_t* alias over the
 * int32_t DMA buffer). Pack saturates; unpack sign-extends exactly.
 */
#define RIC_AUDIO_Q15_MAX_FRAMES 32u

static inline int ric_audio_pack_q15_stereo(
    const int32_t *source, int16_t *scratch, uint32_t frames)
{
    uint32_t i, samples;
    if (!source || !scratch || frames > RIC_AUDIO_Q15_MAX_FRAMES)
        return 0;
    samples = frames * 2u;
    if (ric_rings_buffer_ranges_overlap(
            source, (size_t)samples * sizeof(*source),
            scratch, (size_t)samples * sizeof(*scratch)))
        return 0;
    for (i = 0u; i < samples; ++i) {
        int32_t value = source[i];
        if (value > INT16_MAX) value = INT16_MAX;
        if (value < INT16_MIN) value = INT16_MIN;
        scratch[i] = (int16_t)value;
    }
    return 1;
}

static inline int ric_audio_unpack_q15_stereo(
    const int16_t *scratch, int32_t *destination, uint32_t frames)
{
    uint32_t i, samples;
    if (!scratch || !destination || frames > RIC_AUDIO_Q15_MAX_FRAMES)
        return 0;
    samples = frames * 2u;
    if (ric_rings_buffer_ranges_overlap(
            scratch, (size_t)samples * sizeof(*scratch),
            destination, (size_t)samples * sizeof(*destination)))
        return 0;
    for (i = 0u; i < samples; ++i)
        destination[i] = (int32_t)scratch[i];
    return 1;
}

#endif
