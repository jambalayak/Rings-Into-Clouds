/* SPDX-License-Identifier: GPL-3.0-only
 * Host-tested block planner joining block-level Strummer results with
 * sample-positioned Marbles T1/T3 strum events. T2 remains master clock.
 * It does not call DSP.
 */
#ifndef RIC_RINGS_BLOCK_SCHEDULER_H
#define RIC_RINGS_BLOCK_SCHEDULER_H
#include <stdint.h>
#include "rings_event_scheduler.h"
#define RIC_RINGS_BLOCK_MAX_FRAMES 141u

typedef struct {
    ric_rings_event_scheduler_t *events;
    uint32_t remaining;
    uint32_t planned_frames;
    uint8_t external_pending;
    uint8_t planned;
    uint8_t planned_strum;
    uint8_t planned_external;
    uint8_t planned_sources;
} ric_rings_block_scheduler_t;

static inline void ric_rings_block_scheduler_init(ric_rings_block_scheduler_t *b)
{
 if (!b) return;
 b->events=0; b->remaining=b->planned_frames=0u;
 b->external_pending=b->planned=0u;
 b->planned_strum=b->planned_external=b->planned_sources=0u;
}

/* Begin one complete converted Rings-rate block. external_strum is the
 * single block-level result from one Strummer::Process call. */
static inline int ric_rings_block_begin(ric_rings_block_scheduler_t *b,
                                        ric_rings_event_scheduler_t *events,
                                        uint32_t frames,
                                        uint8_t external_strum)
{
    if (!b || !ric_rings_event_scheduler_valid(events) || !frames ||
        frames > RIC_RINGS_BLOCK_MAX_FRAMES || external_strum > 1u || b->planned)
        return 0;
    b->events = events;
    b->remaining = frames;
    b->planned_frames = 0u;
    b->external_pending = external_strum;
    b->planned = 0u;
    b->planned_strum = 0u;
    b->planned_external = 0u;
    b->planned_sources = 0u;
    return 1;
}

/* Plan exactly one Part::Process call. A due event is observed, not consumed,
 * until commit, so a rejected/cancelled Part call cannot lose the trigger.
 * Returns 1 with a plan, 0 when the block is complete, or -1 on misuse. */
static inline int32_t ric_rings_block_next(ric_rings_block_scheduler_t *b,
                                           uint32_t *frames,
                                           uint8_t *strum,
                                           uint8_t *source_mask)
{
    uint32_t chunk, next_index;
    uint64_t distance;
    uint8_t due = 0u;
    if (!b || !ric_rings_event_scheduler_valid(b->events) || !frames ||
        !strum || !source_mask || b->planned)
        return -1;
    if (!b->remaining) return 0;
    if (b->events->count && b->events->events[0].frame < b->events->cursor)
        return -1;
    if (b->events->count && b->events->events[0].frame == b->events->cursor)
        due = b->events->events[0].source_mask;
    chunk = b->remaining > RIC_RINGS_PART_MAX_CHUNK ?
            RIC_RINGS_PART_MAX_CHUNK : b->remaining;
    next_index = due ? 1u : 0u;
    if (next_index < b->events->count) {
        distance = b->events->events[next_index].frame - b->events->cursor;
        if (!distance) return -1;
        if (distance < chunk) chunk = (uint32_t)distance;
    }
    if (!chunk) return -1;
    b->planned_frames = chunk;
    b->planned_sources = due;
    b->planned_external = b->external_pending;
    b->planned_strum = (uint8_t)(due != 0u || b->external_pending != 0u);
    b->planned = 1u;
    *frames = chunk;
    *strum = b->planned_strum;
    *source_mask = due;
    return 1;
}

/* Commit only the exact outstanding plan. The event is consumed at the
 * chunk's first frame; the scheduler cursor then advances by chunk length. */
static inline int ric_rings_block_commit(ric_rings_block_scheduler_t *b,
                                         uint32_t processed_frames)
{
    uint8_t due_now = 0u;
    uint32_t next_index;
    uint64_t distance;
    uint32_t expected;
    if (!b || !ric_rings_event_scheduler_valid(b->events) || !b->planned ||
        processed_frames != b->planned_frames ||
        processed_frames > b->remaining ||
        UINT64_MAX - b->events->cursor < processed_frames)
        return 0;
    if (b->events->count && b->events->events[0].frame < b->events->cursor)
        return 0;
    if (b->events->count && b->events->events[0].frame == b->events->cursor)
        due_now = b->events->events[0].source_mask;
    if (due_now != b->planned_sources ||
        b->external_pending != b->planned_external)
        return 0;
    expected = b->remaining > RIC_RINGS_PART_MAX_CHUNK ?
               RIC_RINGS_PART_MAX_CHUNK : b->remaining;
    next_index = due_now ? 1u : 0u;
    if (next_index < b->events->count) {
        distance = b->events->events[next_index].frame - b->events->cursor;
        if (!distance) return 0;
        if (distance < expected) expected = (uint32_t)distance;
    }
    if (expected != processed_frames) return 0;
    /* All rejection checks are complete; commit queue and cursor atomically. */
    if (due_now) {
        uint32_t i;
        for (i=1u;i<b->events->count;++i) b->events->events[i-1u]=b->events->events[i];
        --b->events->count;
    }
    b->events->cursor += processed_frames;
    b->remaining -= processed_frames;
    if (b->planned_external) b->external_pending = 0u;
    b->planned = 0u;
    b->planned_frames = 0u;
    b->planned_strum = 0u;
    b->planned_external = 0u;
    b->planned_sources = 0u;
    return 1;
}

static inline void ric_rings_block_cancel_plan(ric_rings_block_scheduler_t *b)
{
    if (!b) return;
    b->planned = 0u;
    b->planned_frames = 0u;
    b->planned_strum = 0u;
    b->planned_external = 0u;
    b->planned_sources = 0u;
}
#endif
