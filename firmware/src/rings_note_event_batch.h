/* SPDX-License-Identifier: GPL-3.0-only
 * Bounded, block-local note-event batch for the Rings input takeover.
 * Source adapters populate this before the CPU1 Rings render boundary.
 */
#ifndef RIC_RINGS_NOTE_EVENT_BATCH_H
#define RIC_RINGS_NOTE_EVENT_BATCH_H

#include <stdint.h>

#define RIC_RINGS_NOTE_EVENT_CAPACITY 16u

enum {
    RIC_RINGS_NOTE_ON = 1u,
    RIC_RINGS_NOTE_OFF = 2u
};
enum {
    RIC_RINGS_NOTE_SOURCE_MIDI = 1u,
    RIC_RINGS_NOTE_SOURCE_KEYBOARD = 2u,
    RIC_RINGS_NOTE_SOURCE_SEQUENCER = 3u,
    RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR = 4u
};

typedef struct {
    uint16_t sample_offset;
    uint8_t kind;
    uint8_t source;
    uint8_t note;
    uint8_t velocity;
} ric_rings_note_event_t;

typedef struct {
    uint16_t block_samples;
    uint8_t count;
    uint8_t overflow;
    ric_rings_note_event_t events[RIC_RINGS_NOTE_EVENT_CAPACITY];
} ric_rings_note_event_batch_t;

static inline void ric_rings_note_event_batch_init(
    ric_rings_note_event_batch_t *batch, uint32_t block_samples)
{
    if (!batch) return;
    batch->block_samples = block_samples <= 65535u
        ? (uint16_t)block_samples : 0u;
    batch->count = 0u;
    batch->overflow = 0u;
}

static inline int ric_rings_note_event_valid(
    const ric_rings_note_event_t *event, uint32_t block_samples)
{
    return event && block_samples > 0u && block_samples <= 65535u &&
        event->sample_offset < block_samples &&
        (event->kind == RIC_RINGS_NOTE_ON || event->kind == RIC_RINGS_NOTE_OFF) &&
        event->source >= RIC_RINGS_NOTE_SOURCE_MIDI &&
        event->source <= RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR &&
        event->note <= 127u && event->velocity <= 127u &&
        (event->kind != RIC_RINGS_NOTE_OFF || event->velocity == 0u);
}

/* Stable insertion: events at the same sample retain source call order. */
static inline int ric_rings_note_event_batch_push(
    ric_rings_note_event_batch_t *batch,
    const ric_rings_note_event_t *event)
{
    uint32_t at;
    if (!batch || !ric_rings_note_event_valid(event, batch->block_samples))
        return 0;
    if (batch->count >= RIC_RINGS_NOTE_EVENT_CAPACITY) {
        batch->overflow = 1u;
        return 0;
    }
    at = batch->count;
    while (at && batch->events[at - 1u].sample_offset > event->sample_offset) {
        batch->events[at] = batch->events[at - 1u];
        --at;
    }
    batch->events[at] = *event;
    batch->count++;
    return 1;
}

/* Atomic batch append: validation/capacity failure leaves events and count
 * unchanged, while setting overflow only for capacity exhaustion. */
static inline int ric_rings_note_event_batch_push_many(
    ric_rings_note_event_batch_t *batch,
    const ric_rings_note_event_t *events, uint32_t count)
{
    ric_rings_note_event_batch_t pending;
    uint32_t i;
    if (!batch || (count && !events) || count > RIC_RINGS_NOTE_EVENT_CAPACITY)
        return 0;
    pending = *batch;
    for (i = 0; i < count; ++i) {
        if (!ric_rings_note_event_batch_push(&pending, &events[i])) {
            if (pending.overflow) batch->overflow = 1u;
            return 0;
        }
    }
    *batch = pending;
    return 1;
}

#endif
