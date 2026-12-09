/* SPDX-License-Identifier: GPL-3.0-only
 * Isolated Marbles -> pinned Rings parameter adapter.
 * Mirrors upstream rings::PerformanceState and rings::Patch float fields,
 * without including C++ DSP headers or connecting to the audio path.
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
    base_pitch_q8 = (int32_t)(base->performance.note * 256.0f +
        (base->performance.note >= 0.0f ? 0.5f : -0.5f));
    base_pitch_q8 += (int32_t)(base->performance.tonic * 256.0f +
        (base->performance.tonic >= 0.0f ? 0.5f : -0.5f));
    base_pitch_q8 += (int32_t)(base->performance.fm * 256.0f +
        (base->performance.fm >= 0.0f ? 0.5f : -0.5f));
    if (base_pitch_q8 > 32767) base_pitch_q8 = 32767;
    if (base_pitch_q8 < -32768) base_pitch_q8 = -32768;
    mod = marbles_routing_pitch_offset_q8(routing, x1, x2,
                                           pitch_span_semitones);
    pitch_q8 = marbles_routing_clamp_q15(base_pitch_q8 + mod);
    if (quantize_scale_mask & 0x0fffu)
        pitch_q8 = marbles_routing_quantize_pitch_q8(
            pitch_q8, quantize_root, quantize_scale_mask);
    out->performance.note = (float)pitch_q8 / 256.0f -
        base->performance.tonic - base->performance.fm;

    /* The pinned Rings Patch exposes only these four continuous controls.
     * Each receives modulation in normalised [0,1] units. */
    if (routing->lane[MARBLES_LANE_X3].destination == MARBLES_ROUTE_STRUCTURE) {
        mod = marbles_routing_modulation(
            &routing->lane[MARBLES_LANE_X3], x3);
        out->patch.structure = base->patch.structure + (float)mod / 32768.0f;
    }
    if (routing->lane[MARBLES_LANE_Y].destination == MARBLES_ROUTE_BRIGHTNESS) {
        mod = marbles_routing_modulation(&routing->lane[MARBLES_LANE_Y], y);
        out->patch.brightness = base->patch.brightness + (float)mod / 32768.0f;
    }
    if (routing->lane[MARBLES_LANE_X1].destination == MARBLES_ROUTE_STRUCTURE) {
        mod = marbles_routing_modulation(&routing->lane[MARBLES_LANE_X1], x1);
        out->patch.structure = base->patch.structure + (float)mod / 32768.0f;
    }
    if (routing->lane[MARBLES_LANE_X2].destination == MARBLES_ROUTE_STRUCTURE) {
        mod = marbles_routing_modulation(&routing->lane[MARBLES_LANE_X2], x2);
        out->patch.structure = base->patch.structure + (float)mod / 32768.0f;
    }
    if (routing->lane[MARBLES_LANE_X3].destination == MARBLES_ROUTE_BRIGHTNESS) {
        mod = marbles_routing_modulation(&routing->lane[MARBLES_LANE_X3], x3);
        out->patch.brightness = base->patch.brightness + (float)mod / 32768.0f;
    }
    if (routing->lane[MARBLES_LANE_X3].destination == MARBLES_ROUTE_DAMPING) {
        mod = marbles_routing_modulation(&routing->lane[MARBLES_LANE_X3], x3);
        out->patch.damping = base->patch.damping + (float)mod / 32768.0f;
    }
    if (routing->lane[MARBLES_LANE_X3].destination == MARBLES_ROUTE_POSITION) {
        mod = marbles_routing_modulation(&routing->lane[MARBLES_LANE_X3], x3);
        out->patch.position = base->patch.position + (float)mod / 32768.0f;
    }
    if (routing->lane[MARBLES_LANE_Y].destination == MARBLES_ROUTE_STRUCTURE) {
        mod = marbles_routing_modulation(&routing->lane[MARBLES_LANE_Y], y);
        out->patch.structure = base->patch.structure + (float)mod / 32768.0f;
    }
    if (routing->lane[MARBLES_LANE_Y].destination == MARBLES_ROUTE_DAMPING) {
        mod = marbles_routing_modulation(&routing->lane[MARBLES_LANE_Y], y);
        out->patch.damping = base->patch.damping + (float)mod / 32768.0f;
    }
    if (routing->lane[MARBLES_LANE_Y].destination == MARBLES_ROUTE_POSITION) {
        mod = marbles_routing_modulation(&routing->lane[MARBLES_LANE_Y], y);
        out->patch.position = base->patch.position + (float)mod / 32768.0f;
    }
#define RIC_CLAMP_PATCH(v) do { if (!(v) || (v) < 0.0f) (v) = 0.0f; \
                                else if ((v) > 1.0f) (v) = 1.0f; } while (0)
    RIC_CLAMP_PATCH(out->patch.structure);
    RIC_CLAMP_PATCH(out->patch.brightness);
    RIC_CLAMP_PATCH(out->patch.damping);
    RIC_CLAMP_PATCH(out->patch.position);
#undef RIC_CLAMP_PATCH
    return 1;
}

/* Keep T1/T2 sample positions and identity intact for a later Strummer
 * consumer. This adapter does not dispatch or trigger the DSP. */
static inline uint8_t marbles_rings_collect_strums(
    const marbles_routing_t *routing,
    uint8_t t1, uint32_t t1_offset, uint8_t t2, uint32_t t2_offset,
    uint32_t block_samples, marbles_strum_event_t *events, uint8_t capacity)
{
    return marbles_routing_collect_strums(routing, t1, t1_offset, t2,
        t2_offset, block_samples, events, capacity);
}
#endif
