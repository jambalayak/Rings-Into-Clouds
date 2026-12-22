/* SPDX-License-Identifier: GPL-3.0-only
 * Standalone absolute-frame Marbles -> Rings Part event scheduler.
 * Host-testable only; no DSP, resampler, mixer, or audio-path calls.
 */
#ifndef RIC_RINGS_EVENT_SCHEDULER_H
#define RIC_RINGS_EVENT_SCHEDULER_H
#include <stdint.h>
#include "rings_event_transaction.h"
/* Keep the upstream Marbles declarations visible to legacy host callers.
 * Scheduler masks themselves use the product-facing RIC T1/T3 enum only. */
#include "marbles_routing.h"
#define RIC_RINGS_EVENT_QUEUE_CAPACITY 16u
#define RIC_RINGS_PART_MAX_CHUNK 24u
#define RIC_RINGS_EVENT_SOURCE_MASK (RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3)
typedef struct { uint64_t frame; uint8_t source_mask; } ric_rings_scheduled_event_t;
typedef struct {
    ric_rings_scheduled_event_t events[RIC_RINGS_EVENT_QUEUE_CAPACITY];
    uint64_t cursor;
    uint8_t count;
} ric_rings_event_scheduler_t;
static inline void ric_rings_event_scheduler_init(ric_rings_event_scheduler_t *s, uint64_t first_frame)
{
    uint32_t i;
    if (!s) return;
    s->cursor = first_frame; s->count = 0u;
    for (i = 0u; i < RIC_RINGS_EVENT_QUEUE_CAPACITY; ++i) {
        s->events[i].frame = 0u; s->events[i].source_mask = 0u;
    }
}
static inline int ric_rings_event_scheduler_valid(const ric_rings_event_scheduler_t *s)
{
 uint32_t i;
 if (!s || s->count > RIC_RINGS_EVENT_QUEUE_CAPACITY) return 0;
 for (i=0u;i<s->count;++i) {
  const ric_rings_scheduled_event_t *v=&s->events[i];
  if (!v->source_mask || (v->source_mask & (uint8_t)~RIC_RINGS_EVENT_SOURCE_MASK) ||
      v->frame<s->cursor || (i && s->events[i-1u].frame>=v->frame)) return 0;
 }
 return 1;
}
static inline int ric_rings_event_schedule(ric_rings_event_scheduler_t *s, uint64_t frame, uint8_t mask)
{
    uint32_t i, at;
    if (!ric_rings_event_scheduler_valid(s) || !mask ||
        (mask & (uint8_t)~RIC_RINGS_EVENT_SOURCE_MASK) || frame < s->cursor) return 0;
    for (i = 0u; i < s->count; ++i) if (s->events[i].frame == frame) {
        s->events[i].source_mask |= mask; return 1;
    }
    if (s->count >= RIC_RINGS_EVENT_QUEUE_CAPACITY) return 0;
    at = s->count;
    while (at && s->events[at - 1u].frame > frame) { s->events[at] = s->events[at - 1u]; --at; }
    s->events[at].frame = frame; s->events[at].source_mask = mask; ++s->count;
    return 1;
}
/* Consume a due event at cursor; T1/T3 at the same frame have already coalesced. */
static inline uint8_t ric_rings_event_take_due(ric_rings_event_scheduler_t *s)
{
    uint8_t mask;
    uint32_t i;
    if (!ric_rings_event_scheduler_valid(s) || !s->count || s->events[0].frame != s->cursor) return 0u;
    mask = s->events[0].source_mask;
    for (i = 1u; i < s->count; ++i) s->events[i - 1u] = s->events[i];
    --s->count;
    return mask;
}
/* Zero means take a due event first (or no frames remain). */
static inline uint32_t ric_rings_event_next_chunk(const ric_rings_event_scheduler_t *s, uint32_t remaining)
{
    uint32_t chunk;
    uint64_t distance;
    if (!ric_rings_event_scheduler_valid(s) || !remaining) return 0u;
    if (s->count && s->events[0].frame == s->cursor) return 0u;
    chunk = remaining > RIC_RINGS_PART_MAX_CHUNK ? RIC_RINGS_PART_MAX_CHUNK : remaining;
    if (s->count) {
        distance = s->events[0].frame - s->cursor;
        if (distance < chunk) chunk = (uint32_t)distance;
    }
    return chunk;
}
/* Advance only when frames fit wholly before the next event and within 24. */
static inline int ric_rings_event_advance(ric_rings_event_scheduler_t *s, uint32_t frames)
{
    if (!ric_rings_event_scheduler_valid(s) || !frames ||
        ric_rings_event_next_chunk(s, frames) != frames ||
        UINT64_MAX - s->cursor < frames) return 0;
    s->cursor += frames; return 1;
}
#endif
