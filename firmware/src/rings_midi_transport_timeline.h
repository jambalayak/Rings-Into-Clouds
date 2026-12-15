#ifndef RINGS_MIDI_TRANSPORT_TIMELINE_H
#define RINGS_MIDI_TRANSPORT_TIMELINE_H

#include <stdint.h>

/* One bounded audio-block view of the 64-entry MIDI input ring. The queue's
 * original ordinal is retained so equal-offset transport commands execute
 * in FIFO order (Start/Stop order is musically significant). */
#define RIC_MIDI_TRANSPORT_EVENT_CAPACITY 64u

enum {
    RIC_MIDI_TRANSPORT_CLOCK = 0u,
    RIC_MIDI_TRANSPORT_START = 1u,
    RIC_MIDI_TRANSPORT_CONTINUE = 2u,
    RIC_MIDI_TRANSPORT_STOP = 3u
};

typedef struct {
    uint16_t sample_offset;
    uint8_t kind;
    uint8_t ordinal;
} ric_midi_transport_event_t;

typedef struct {
    ric_midi_transport_event_t events[RIC_MIDI_TRANSPORT_EVENT_CAPACITY];
    uint8_t count;
    uint8_t overflow;
} ric_midi_transport_timeline_t;

static inline void ric_midi_transport_timeline_init(ric_midi_transport_timeline_t *t)
{
    if (!t) return;
    t->count = 0u;
    t->overflow = 0u;
}

/* Stable insertion by sample offset, then original FIFO ordinal. No event-kind
 * priority is imposed: coincident FA/FC/FB commands retain their wire order. */
static inline int ric_midi_transport_timeline_push(
    ric_midi_transport_timeline_t *t, uint32_t offset,
    uint32_t block_samples, uint8_t kind, uint8_t ordinal)
{
    uint32_t at;
    ric_midi_transport_event_t e;
    if (!t || t->overflow || !block_samples || block_samples > 65535u ||
        offset >= block_samples || kind > RIC_MIDI_TRANSPORT_STOP)
        return 0;
    if (t->count >= RIC_MIDI_TRANSPORT_EVENT_CAPACITY) {
        t->count = 0u;
        t->overflow = 1u;
        return 0;
    }
    e.sample_offset = (uint16_t)offset;
    e.kind = kind;
    e.ordinal = ordinal;
    at = t->count;
    while (at && (t->events[at - 1u].sample_offset > e.sample_offset ||
           (t->events[at - 1u].sample_offset == e.sample_offset &&
            t->events[at - 1u].ordinal > e.ordinal))) {
        t->events[at] = t->events[at - 1u];
        --at;
    }
    t->events[at] = e;
    ++t->count;
    return 1;
}

#endif
