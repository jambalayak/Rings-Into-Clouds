#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_midi_transport_timeline.h"

static void ordering(void)
{
    ric_midi_transport_timeline_t t;
    ric_midi_transport_timeline_init(&t);
    /* FIFO offsets are nondecreasing; equal-offset commands retain wire order. */
    assert(ric_midi_transport_timeline_push(&t, 8, 64, RIC_MIDI_TRANSPORT_CLOCK));
    assert(ric_midi_transport_timeline_push(&t, 8, 64, RIC_MIDI_TRANSPORT_START));
    assert(ric_midi_transport_timeline_push(&t, 20, 64, RIC_MIDI_TRANSPORT_STOP));
    assert(ric_midi_transport_timeline_push(&t, 20, 64, RIC_MIDI_TRANSPORT_START));
    assert(ric_midi_transport_timeline_push(&t, 20, 64, RIC_MIDI_TRANSPORT_CONTINUE));
    assert(t.count == 5 && !t.overflow);
    assert(t.events[0].sample_offset == 8 && t.events[0].kind == RIC_MIDI_TRANSPORT_CLOCK);
    assert(t.events[1].sample_offset == 8 && t.events[1].kind == RIC_MIDI_TRANSPORT_START);
    assert(t.events[2].sample_offset == 20 && t.events[2].kind == RIC_MIDI_TRANSPORT_STOP);
    assert(t.events[3].sample_offset == 20 && t.events[3].kind == RIC_MIDI_TRANSPORT_START);
    assert(t.events[4].sample_offset == 20 && t.events[4].kind == RIC_MIDI_TRANSPORT_CONTINUE);

    /* A backwards timestamp cannot be sorted without breaking FIFO semantics. */
    ric_midi_transport_timeline_init(&t);
    assert(ric_midi_transport_timeline_push(&t, 20, 64, RIC_MIDI_TRANSPORT_STOP));
    assert(!ric_midi_transport_timeline_push(&t, 8, 64, RIC_MIDI_TRANSPORT_CLOCK));
    assert(t.overflow && t.count == 0);
    assert(!ric_midi_transport_timeline_push(&t, 20, 64, RIC_MIDI_TRANSPORT_START));

    /* Start followed by Stop is intentionally not reordered by kind. */
    ric_midi_transport_timeline_init(&t);
    assert(ric_midi_transport_timeline_push(&t, 7, 64, RIC_MIDI_TRANSPORT_START));
    assert(ric_midi_transport_timeline_push(&t, 7, 64, RIC_MIDI_TRANSPORT_STOP));
    assert(t.events[0].kind == RIC_MIDI_TRANSPORT_START);
    assert(t.events[1].kind == RIC_MIDI_TRANSPORT_STOP);
}

static void bounds_and_overflow(void)
{
    ric_midi_transport_timeline_t t;
    ric_midi_transport_timeline_init(&t);
    assert(!ric_midi_transport_timeline_push(&t, 64, 64, RIC_MIDI_TRANSPORT_CLOCK));
    assert(!ric_midi_transport_timeline_push(&t, 0, 0, RIC_MIDI_TRANSPORT_CLOCK));
    assert(!ric_midi_transport_timeline_push(&t, 0, 64, 99));
    for (uint32_t i = 0; i < RIC_MIDI_TRANSPORT_EVENT_CAPACITY; ++i)
        assert(ric_midi_transport_timeline_push(&t, i % 64u, 64, RIC_MIDI_TRANSPORT_CLOCK));
    assert(t.count == 64 && !t.overflow);
    assert(!ric_midi_transport_timeline_push(&t, 63, 64, RIC_MIDI_TRANSPORT_START));
    assert(t.overflow && t.count == 0);
    assert(!ric_midi_transport_timeline_push(&t, 0, 64, RIC_MIDI_TRANSPORT_START));
}

int main(void)
{
    ordering();
    bounds_and_overflow();
    puts("MIDI TRANSPORT TIMELINE: PASS");
    return 0;
}
