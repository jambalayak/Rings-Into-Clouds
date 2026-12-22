/* SPDX-License-Identifier: GPL-3.0-only
 * Host-testable streaming bridge for one Rings Part instance.
 * This joins the existing rate converter, Strummer ABI and event/block schedulers.
 * It is deliberately not included by the production mixer yet.
 */
#ifndef RIC_RINGS_STREAM_BRIDGE_H
#define RIC_RINGS_STREAM_BRIDGE_H
#include <stdint.h>
#include "rings_clouds_abi.h"
#include "rings_rate_adapter.h"
#include "rings_block_scheduler.h"
#include "rings_buffer_ranges.h"

#define RIC_RINGS_STREAM_MAX_EVENTS 16u
#define RIC_RINGS_STREAM_MAX_OUTPUT 130u

typedef struct {
    int32_t (*validate)(const ric_rings_performance_t *, const ric_rings_patch_t *);
    int32_t (*strummer)(const float *, uint32_t, ric_rings_performance_t *);
    int32_t (*process)(const ric_rings_performance_t *, const ric_rings_patch_t *,
                       const float *, float *, float *, uint32_t,
                       const ric_rings_strum_event_t *, uint32_t);
} ric_rings_stream_ops_t;

static inline int32_t ric_rings_stream_abi_validate(
    const ric_rings_performance_t *performance, const ric_rings_patch_t *patch)
{ return ric_rings_validate_stream_inputs(performance, patch); }
static inline int32_t ric_rings_stream_abi_strummer(
    const float *exciter, uint32_t frames, ric_rings_performance_t *performance)
{
    return ric_rings_strummer_process(exciter, frames, performance);
}
static inline int32_t ric_rings_stream_abi_process(
    const ric_rings_performance_t *performance, const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_strum_event_t *events, uint32_t event_count)
{
    return ric_rings_process_events(performance, patch, input, out, aux,
                                    frames, events, event_count);
}
static inline void ric_rings_stream_bind_abi(ric_rings_stream_ops_t *ops)
{
    if (!ops) return;
    ops->validate = ric_rings_stream_abi_validate;
    ops->strummer = ric_rings_stream_abi_strummer;
    ops->process = ric_rings_stream_abi_process;
}

typedef struct {
    ric_rate_converter_t to_rings;
    ric_rate_converter_t to_fm;
    ric_rings_event_scheduler_t events;
    ric_rings_block_scheduler_t block;
    float exciter[RIC_RATE_MAX_OUTPUT_BLOCK];
    float rings_out[RIC_RATE_MAX_OUTPUT_BLOCK];
    float rings_aux[RIC_RATE_MAX_OUTPUT_BLOCK];
    float fm_out[RIC_RINGS_STREAM_MAX_OUTPUT];
    float fm_aux[RIC_RINGS_STREAM_MAX_OUTPUT];
    uint64_t input_frames;
    uint64_t rings_frames;
    uint8_t faulted;
} ric_rings_stream_t;

typedef struct {
    uint32_t input_offset;
    uint8_t source_mask;
} ric_rings_stream_event_t;

static inline void ric_rings_stream_init(ric_rings_stream_t *s)
{
    if (!s) return;
    ric_rate_converter_init(&s->to_rings, 0u);
    ric_rate_converter_init(&s->to_fm, 1u);
    /* Complement the 136:125 interpolator phase. This makes the cascaded
     * converter emit exactly one FM-rate frame per FM input frame, including
     * across arbitrary block boundaries (rather than accumulating a startup
     * rounding sample). */
    s->to_fm.phase = RIC_RATE_DOWN_M - 1u;
    ric_rings_event_scheduler_init(&s->events, 0u);
    s->block.events = 0;
    s->block.remaining = s->block.planned_frames = 0u;
    s->block.external_pending = s->block.planned = 0u;
    s->block.planned_strum = s->block.planned_external = s->block.planned_sources = 0u;
    s->input_frames = s->rings_frames = 0u;
    s->faulted = 0u;
}

/* Process one FM-1 mono excitation block. T1/T3 offsets are relative to this
 * input block. The Strummer runs once on the complete converted block; Part
 * calls are split at <=24 frames and at each event boundary. OUT/AUX remain
 * independent stereo channels through the return-rate converter.
 *
 * The scheduler is copied before event insertion, so invalid/overflowing event
 * batches cannot partially modify its queue. Pure validation happens before
 * converter/DSP mutation. Any later failure latches faulted; recovery requires
 * reinitialising both DSP (ric_dsp_init) and this stream (ric_rings_stream_init).
 */
static inline int32_t ric_rings_stream_process(
    ric_rings_stream_t *s, const ric_rings_stream_ops_t *ops,
    ric_rings_performance_t *performance, const ric_rings_patch_t *patch,
    const float *input, uint32_t input_frames,
    const ric_rings_stream_event_t *new_events, uint32_t event_count,
    float *out, float *aux, uint32_t output_capacity)
{
    ric_rings_event_scheduler_t pending;
    uint32_t i, j, converted = 0u, returned = 0u, n, block_offset = 0u;
    uint32_t expected_rings, expected_fm;
    int32_t plan;
    uint8_t planned_strum, source_mask;
    float a[2], b[2];
    if (!s || s->faulted || !ops || !ops->validate || !ops->strummer || !ops->process || !performance ||
        !patch || !input || !out || !aux || out == aux || !input_frames ||
        input_frames > RIC_RATE_MAX_INPUT_BLOCK ||
        event_count > RIC_RINGS_STREAM_MAX_EVENTS ||
        (event_count && !new_events) || output_capacity > RIC_RINGS_STREAM_MAX_OUTPUT)
        return -1;
    /* Caller-owned inputs must not alias persistent bridge state: converter
     * pushes and scratch writes happen while the input block is still read. */
    if (ric_rings_buffer_ranges_overlap(input, (size_t)input_frames * sizeof(float),
                                        s, sizeof(*s)) ||
        ric_rings_buffer_ranges_overlap(performance, sizeof(*performance),
                                        s, sizeof(*s)) ||
        ric_rings_buffer_ranges_overlap(patch, sizeof(*patch), s, sizeof(*s)) ||
        ric_rings_buffer_ranges_overlap(performance, sizeof(*performance),
                                        patch, sizeof(*patch)))
        return -1;
    if (ops->validate(performance, patch) != 0) return -1;
    if (UINT64_MAX - s->input_frames < input_frames) return -1;
    expected_rings = (input_frames * RIC_RATE_UP_L - s->to_rings.phase +
                      RIC_RATE_UP_M - 1u) / RIC_RATE_UP_M;
    if (!expected_rings || expected_rings > RIC_RATE_MAX_OUTPUT_BLOCK) return -1;
    expected_fm = (expected_rings * RIC_RATE_DOWN_L - s->to_fm.phase +
                   RIC_RATE_DOWN_M - 1u) / RIC_RATE_DOWN_M;
    if (expected_fm > output_capacity || expected_fm > RIC_RINGS_STREAM_MAX_OUTPUT ||
        ric_rings_buffer_ranges_overlap(out, (size_t)expected_fm * sizeof(float),
                                        aux, (size_t)expected_fm * sizeof(float)) ||
        ric_rings_buffer_ranges_overlap(out, (size_t)expected_fm * sizeof(float),
                                        s, sizeof(*s)) ||
        ric_rings_buffer_ranges_overlap(aux, (size_t)expected_fm * sizeof(float),
                                        s, sizeof(*s)) ||
        ric_rings_buffer_ranges_overlap(out, (size_t)expected_fm * sizeof(float),
                                        performance, sizeof(*performance)) ||
        ric_rings_buffer_ranges_overlap(aux, (size_t)expected_fm * sizeof(float),
                                        performance, sizeof(*performance)) ||
        ric_rings_buffer_ranges_overlap(out, (size_t)expected_fm * sizeof(float),
                                        patch, sizeof(*patch)) ||
        ric_rings_buffer_ranges_overlap(aux, (size_t)expected_fm * sizeof(float),
                                        patch, sizeof(*patch)))
        return -1;
    pending = s->events;
    for (i = 0u; i < event_count; ++i) {
        uint64_t absolute_input, mapped;
        if (new_events[i].input_offset >= input_frames ||
            !new_events[i].source_mask ||
            (new_events[i].source_mask & (uint8_t)~RIC_RINGS_EVENT_SOURCE_MASK) ||
            UINT64_MAX - s->input_frames < new_events[i].input_offset)
            return -1;
        absolute_input = s->input_frames + new_events[i].input_offset;
        mapped = ric_rate_event_frame(absolute_input, 0u);
        if (!ric_rings_event_schedule(&pending, mapped, new_events[i].source_mask))
            return -1;
    }
    /* All failures after this point are terminal until coordinated DSP and
     * stream reinitialisation; retrying a partially advanced state is unsafe. */
    s->faulted = 1u;
    /* Convert mono excitation to the Rings rate, duplicating it only for the
     * converter's stereo input interface. The Rings exciter itself stays mono. */
    for (i = 0u; i < input_frames; ++i) {
        uint32_t k = ric_rate_converter_push(&s->to_rings, input[i], input[i], a, b);
        for (j = 0u; j < k; ++j) {
            if (converted >= RIC_RATE_MAX_OUTPUT_BLOCK) return -1;
            s->exciter[converted++] = a[j];
        }
    }
    if (converted != expected_rings) return -1;
    if (ops->strummer(s->exciter, converted, performance) != 0) return -1;
    s->events = pending;
    if (!ric_rings_block_begin(&s->block, &s->events, converted,
                               performance->strum ? 1u : 0u))
        return -1;
    while ((plan = ric_rings_block_next(&s->block, &n,
                                         &planned_strum, &source_mask)) > 0) {
        ric_rings_strum_event_t event;
        ric_rings_performance_t chunk_performance = *performance;
        uint32_t event_count_for_call = 0u;
        if (!n || n > RIC_RATE_PART_MAX_FRAMES || block_offset + n > converted)
            return -1;
        /* The Strummer's block-level strum is consumed once. T1/T2 are
         * delivered separately as sample-positioned events. */
        chunk_performance.strum = s->block.planned_external ? 1u : 0u;
        if (source_mask) {
            event.sample_offset = 0u;
            event.source_mask = source_mask;
            event.reserved = 0u;
            event_count_for_call = 1u;
        }
        if (ops->process(&chunk_performance, patch, s->exciter + block_offset,
                         s->rings_out + block_offset, s->rings_aux + block_offset, n,
                         event_count_for_call ? &event : 0, event_count_for_call) != 0)
            return -1;
        if (!ric_rings_block_commit(&s->block, n)) return -1;
        block_offset += n;
        (void)planned_strum;
    }
    if (plan < 0 || block_offset != converted || s->block.remaining || s->block.planned)
        return -1;
    s->rings_frames += converted;
    /* Downsample independent OUT and AUX streams back to FM-1 rate. */
    for (i = 0u; i < converted; ++i) {
        uint32_t k = ric_rate_converter_push(&s->to_fm, s->rings_out[i],
                                             s->rings_aux[i], a, b);
        for (j = 0u; j < k; ++j) {
            if (returned >= output_capacity || returned >= RIC_RINGS_STREAM_MAX_OUTPUT)
                return -1;
            s->fm_out[returned] = a[j];
            s->fm_aux[returned] = b[j];
            ++returned;
        }
    }
    for (i = 0u; i < returned; ++i) { out[i] = s->fm_out[i]; aux[i] = s->fm_aux[i]; }
    s->input_frames += input_frames;
    if (returned != expected_fm) return -1;
    s->faulted = 0u;
    return (int32_t)returned;
}

#endif
