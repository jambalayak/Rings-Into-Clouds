#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_midi_transport_timeline.h"

static void ordering(void)
{
    ric_midi_transport_timeline_t t;
    ric_midi_transport_timeline_init(&t);
    /* Deliberately insert in reverse sample order. At a shared sample,
     * Start then Stop must remain distinct from Stop then Start. */
    assert(ric_midi_transport_timeline_push(&t, 20, 64, RIC_MIDI_TRANSPORT_STOP, 3));
    assert(ric_midi_transport_timeline_push(&t, 8, 64, RIC_MIDI_TRANSPORT_CLOCK, 1));
    assert(ric_midi_transport_timeline_push(&t, 8, 64, RIC_MIDI_TRANSPORT_START, 0));
    assert(ric_midi_transport_timeline_push(&t, 20, 64, RIC_MIDI_TRANSPORT_START, 2));
    assert(ric_midi_transport_timeline_push(&t, 20, 64, RIC_MIDI_TRANSPORT_CONTINUE, 4));
    assert(t.count == 5 && !t.overflow);
    assert(t.events[0].sample_offset == 8 && t.events[0].kind == RIC_MIDI_TRANSPORT_START);
    assert(t.events[1].sample_offset == 8 && t.events[1].kind == RIC_MIDI_TRANSPORT_CLOCK);
    assert(t.events[2].sample_offset == 20 && t.events[2].kind == RIC_MIDI_TRANSPORT_START);
    assert(t.events[3].sample_offset == 20 && t.events[3].kind == RIC_MIDI_TRANSPORT_STOP);
    assert(t.events[4].sample_offset == 20 && t.events[4].kind == RIC_MIDI_TRANSPORT_CONTINUE);

    /* Reverse FIFO order at the same sample must also be preserved. */
    ric_midi_transport_timeline_init(&t);
    assert(ric_midi_transport_timeline_push(&t, 7, 64, RIC_MIDI_TRANSPORT_START, 9));
    assert(ric_midi_transport_timeline_push(&t, 7, 64, RIC_MIDI_TRANSPORT_STOP, 8));
    assert(t.events[0].kind == RIC_MIDI_TRANSPORT_STOP);
    assert(t.events[1].kind == RIC_MIDI_TRANSPORT_START);
}

static void bounds_and_overflow(void)
{
    ric_midi_transport_timeline_t t;
    ric_midi_transport_timeline_init(&t);
    assert(!ric_midi_transport_timeline_push(&t, 64, 64, RIC_MIDI_TRANSPORT_CLOCK, 0));
    assert(!ric_midi_transport_timeline_push(&t, 0, 0, RIC_MIDI_TRANSPORT_CLOCK, 0));
    assert(!ric_midi_transport_timeline_push(&t, 0, 64, 99, 0));
    for (uint32_t i = 0; i < RIC_MIDI_TRANSPORT_EVENT_CAPACITY; ++i)
        assert(ric_midi_transport_timeline_push(&t, i % 64u, 64, RIC_MIDI_TRANSPORT_CLOCK, (uint8_t)i));
    assert(t.count == 64 && !t.overflow);
    assert(!ric_midi_transport_timeline_push(&t, 0, 64, RIC_MIDI_TRANSPORT_START, 0));
    assert(t.overflow && t.count == 0);
    assert(!ric_midi_transport_timeline_push(&t, 0, 64, RIC_MIDI_TRANSPORT_START, 0));
}

int main(void)
{
    ordering();
    bounds_and_overflow();
    puts("MIDI TRANSPORT TIMELINE: PASS");
    return 0;
}
