#ifndef RINGS_MIDI_SEQ_EVENT_CURSOR_H
#define RINGS_MIDI_SEQ_EVENT_CURSOR_H
#include <stdint.h>
#include "rings_midi_grid_timeline.h"
#define RIC_MIDI_SEQ_EVENT_CAPACITY 32u
enum {
    RIC_MIDI_SEQ_EVENT_GATE_RELEASE = 0u,
    RIC_MIDI_SEQ_EVENT_NUDGE_LATE = 1u,
    RIC_MIDI_SEQ_EVENT_NUDGE_EARLY = 2u,
    RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY = 3u,
    RIC_MIDI_SEQ_EVENT_RATCHET = 4u
};
typedef struct {
    uint16_t sample_offset;
    uint8_t kind;
    uint8_t ordinal;
} ric_midi_seq_event_t;
typedef struct {
    ric_midi_seq_event_t events[RIC_MIDI_SEQ_EVENT_CAPACITY];
    uint8_t count;
    uint8_t overflow;
} ric_midi_seq_event_cursor_t;
static inline void ric_midi_seq_event_cursor_init(ric_midi_seq_event_cursor_t *c)
{
    if (!c) return;
    c->count=0u; c->overflow=0u;
}
static inline int ric_midi_seq_event_cursor_push(ric_midi_seq_event_cursor_t *c,
                                                  uint32_t offset, uint32_t block_samples,
                                                  uint8_t kind, uint8_t ordinal)
{
    uint32_t at;
    ric_midi_seq_event_t e;
    if (!c || c->overflow || !block_samples || block_samples>65535u ||
        offset>=block_samples || kind>RIC_MIDI_SEQ_EVENT_RATCHET) return 0;
    if (c->count>=RIC_MIDI_SEQ_EVENT_CAPACITY) {
        c->count=0u; c->overflow=1u; return 0;
    }
    e.sample_offset=(uint16_t)offset; e.kind=kind; e.ordinal=ordinal;
    at=c->count;
    while (at && (c->events[at-1u].sample_offset>e.sample_offset ||
           (c->events[at-1u].sample_offset==e.sample_offset &&
            c->events[at-1u].kind>e.kind))) {
        c->events[at]=c->events[at-1u]; --at;
    }
    c->events[at]=e; c->count++; return 1;
}
static inline int ric_midi_seq_event_cursor_push_threshold(
    ric_midi_seq_event_cursor_t *c,
    uint32_t phase_before, uint32_t remainder_before,
    uint32_t phase_after, uint32_t remainder_after, uint32_t threshold,
    uint32_t sample_before, uint32_t sample_after, uint32_t block_samples,
    uint8_t include_segment_end, uint8_t kind, uint8_t ordinal)
{
    uint32_t offset;
    if (!ric_midi_grid_threshold_sample_offset(phase_before,remainder_before,
        phase_after,remainder_after,threshold,sample_before,sample_after,
        block_samples,include_segment_end,&offset)) return 0;
    return ric_midi_seq_event_cursor_push(c,offset,block_samples,kind,ordinal);
}
#endif
