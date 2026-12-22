/* SPDX-License-Identifier: GPL-3.0-only
 * Isolated Marbles -> pinned Rings parameter adapter.
 * Mirrors upstream rings::PerformanceState and rings::Patch float fields,
 * without including C++ DSP headers or connecting to the audio path. The
 * parameter structs below are a testable projection, NOT ABI-compatible
 * replacements for rings::PerformanceState or rings::Patch.
 */
#ifndef RIC_MARBLES_RINGS_ADAPTER_H
#define RIC_MARBLES_RINGS_ADAPTER_H
#include <stdint.h>
#include "marbles_routing.h"

typedef struct {
    float note;
    float tonic;
    float fm;
} marbles_rings_performance_t;

typedef struct {
    float structure;
    float brightness;
    float damping;
    float position;
} marbles_rings_patch_t;

typedef struct {
    marbles_rings_performance_t performance;
    marbles_rings_patch_t patch;
} marbles_rings_params_t;

/* Inputs are independent Q15 Marbles lanes. Base is copied first, then
 * modulation is applied to the copy. Values in Rings Patch are [0,1].
 * pitch_span_semitones is bounded to +/-48 semitones. A zero scale mask
 * disables quantisation; otherwise pitch is quantised relative to root.
 * Returns 1 on success, 0 for invalid pointers. */
static inline int marbles_rings_apply(
    const marbles_routing_t *routing,
    const marbles_rings_params_t *base,
    int16_t x1, int16_t x2, int16_t x3, int16_t y,
    uint8_t pitch_span_semitones, uint8_t quantize_root,
    uint16_t quantize_scale_mask,
    marbles_rings_params_t *out)
{
    int16_t pitch_q8;
    int32_t base_pitch_q8;
    int16_t mod;
    if (!routing || !base || !out) return 0;
    *out = *base;

    /* Rings computes note + tonic + fm internally. Modulate its note field
     * so the base tonic/FM controls remain untouched. */
    mod = marbles_routing_pitch_offset_q8_all(routing, x1, x2, x3, y,
                                                pitch_span_semitones);
    /* With no pitch modulation and no quantiser, preserve the base float
     * bit-for-bit rather than needlessly rounding it to Q8. */
    if (mod || (quantize_scale_mask & 0x0fffu)) {
        float base_total = base->performance.note +
            base->performance.tonic + base->performance.fm;
        base_pitch_q8 = (int32_t)(base_total * 256.0f +
            (base_total >= 0.0f ? 0.5f : -0.5f));
        if (base_pitch_q8 > 32767) base_pitch_q8 = 32767;
        if (base_pitch_q8 < -32768) base_pitch_q8 = -32768;
        pitch_q8 = marbles_routing_clamp_q15(base_pitch_q8 + mod);
        if (quantize_scale_mask & 0x0fffu)
            pitch_q8 = marbles_routing_quantize_pitch_q8(
                pitch_q8, quantize_root, quantize_scale_mask);
        out->performance.note = (float)pitch_q8 / 256.0f -
            base->performance.tonic - base->performance.fm;
    }

    /* Sum every lane assigned to each real Rings Patch field. Multiple
     * lanes targeting one parameter add together instead of overwriting. */
#define RIC_LANE_SOURCE(i) ((i)==MARBLES_LANE_X1 ? x1 : \
                            (i)==MARBLES_LANE_X2 ? x2 : \
                            (i)==MARBLES_LANE_X3 ? x3 : y)
#define RIC_DEST_MOD(dest) ( \
    (routing->lane[0].destination == (dest) ? marbles_routing_modulation(&routing->lane[0], x1) : 0) + \
    (routing->lane[1].destination == (dest) ? marbles_routing_modulation(&routing->lane[1], x2) : 0) + \
    (routing->lane[2].destination == (dest) ? marbles_routing_modulation(&routing->lane[2], x3) : 0) + \
    (routing->lane[3].destination == (dest) ? marbles_routing_modulation(&routing->lane[3], y) : 0))
    out->patch.structure = base->patch.structure +
        (float)RIC_DEST_MOD(MARBLES_ROUTE_STRUCTURE) / 32768.0f;
    out->patch.brightness = base->patch.brightness +
        (float)RIC_DEST_MOD(MARBLES_ROUTE_BRIGHTNESS) / 32768.0f;
    out->patch.damping = base->patch.damping +
        (float)RIC_DEST_MOD(MARBLES_ROUTE_DAMPING) / 32768.0f;
    out->patch.position = base->patch.position +
        (float)RIC_DEST_MOD(MARBLES_ROUTE_POSITION) / 32768.0f;
#undef RIC_DEST_MOD
#define RIC_CLAMP_PATCH(v) do { if (!(v) || (v) < 0.0f) (v) = 0.0f; \
                                else if ((v) > 1.0f) (v) = 1.0f; } while (0)
    RIC_CLAMP_PATCH(out->patch.structure);
    RIC_CLAMP_PATCH(out->patch.brightness);
    RIC_CLAMP_PATCH(out->patch.damping);
    RIC_CLAMP_PATCH(out->patch.position);
#undef RIC_CLAMP_PATCH
    return 1;
}

/* Keep T1/T3 sample positions and identity intact for a later Strummer
 * consumer. T2 is the master clock and is not a Rings strum input. */
static inline uint8_t marbles_rings_collect_strums(
    const marbles_routing_t *routing,
    uint8_t t1, uint32_t t1_offset, uint8_t t3, uint32_t t3_offset,
    uint32_t block_samples, marbles_strum_event_t *events, uint8_t capacity)
{
    return marbles_routing_collect_strums(routing, t1, t1_offset, t3,
        t3_offset, block_samples, events, capacity);
}
#endif
