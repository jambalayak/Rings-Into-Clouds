#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_midi_seq_event_cursor.h"
int main(void)
{
    ric_midi_seq_event_cursor_t c;
    ric_midi_seq_event_cursor_init(&c);
    /* Old-tempo segment ends inclusively at the sixth pulse. Insert events
     * out of order; same-sample NUDGE must precede the step boundary. */
    assert(ric_midi_seq_event_cursor_push_threshold(&c,0,0,100,0,80,0,32,64,1,RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY,2));
    assert(ric_midi_seq_event_cursor_push_threshold(&c,0,0,100,0,50,0,32,64,1,RIC_MIDI_SEQ_EVENT_NUDGE_LATE,1));
    assert(ric_midi_seq_event_cursor_push_threshold(&c,0,0,100,0,40,0,32,64,1,RIC_MIDI_SEQ_EVENT_GATE_RELEASE,0));
    assert(ric_midi_seq_event_cursor_push_threshold(&c,0,0,100,0,80,0,32,64,1,RIC_MIDI_SEQ_EVENT_NUDGE_EARLY,3));
    assert(ric_midi_seq_event_cursor_push_threshold(&c,0,0,100,0,100,0,32,64,1,RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY,4));
    /* New-tempo segment starts at the boundary. A ratchet is due later; an
     * event exactly at the block end is deferred. */
    assert(ric_midi_seq_event_cursor_push_threshold(&c,100,0,200,0,150,32,64,64,0,RIC_MIDI_SEQ_EVENT_RATCHET,5));
    assert(!ric_midi_seq_event_cursor_push_threshold(&c,100,0,200,0,200,32,64,64,0,RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY,6));
    assert(c.count==6 && !c.overflow);
    assert(c.events[0].sample_offset==13 && c.events[0].kind==RIC_MIDI_SEQ_EVENT_GATE_RELEASE);
    assert(c.events[1].sample_offset==16 && c.events[1].kind==RIC_MIDI_SEQ_EVENT_NUDGE_LATE);
    assert(c.events[2].sample_offset==26 && c.events[2].kind==RIC_MIDI_SEQ_EVENT_NUDGE_EARLY);
    assert(c.events[3].sample_offset==26 && c.events[3].kind==RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY);
    assert(c.events[4].sample_offset==32 && c.events[4].kind==RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY);
    assert(c.events[5].sample_offset==48 && c.events[5].kind==RIC_MIDI_SEQ_EVENT_RATCHET);
    /* At one sample, preserve the sequencer's state-machine order even
     * when producers discover events in a different order: gate release,
     * late NUDGE, early NUDGE, step boundary, then ratchet. */
    ric_midi_seq_event_cursor_init(&c);
    assert(ric_midi_seq_event_cursor_push(&c,21,64,RIC_MIDI_SEQ_EVENT_RATCHET,4));
    assert(ric_midi_seq_event_cursor_push(&c,21,64,RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY,3));
    assert(ric_midi_seq_event_cursor_push(&c,21,64,RIC_MIDI_SEQ_EVENT_NUDGE_EARLY,2));
    assert(ric_midi_seq_event_cursor_push(&c,21,64,RIC_MIDI_SEQ_EVENT_GATE_RELEASE,0));
    assert(ric_midi_seq_event_cursor_push(&c,21,64,RIC_MIDI_SEQ_EVENT_NUDGE_LATE,1));
    assert(c.count==5 && !c.overflow);
    for (uint32_t i=0;i<5u;i++)
        assert(c.events[i].sample_offset==21u && c.events[i].kind==i);
    /* Stable order for coincident events of the same kind. */
    ric_midi_seq_event_cursor_init(&c);
    assert(ric_midi_seq_event_cursor_push(&c,9,64,RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY,1));
    assert(ric_midi_seq_event_cursor_push(&c,9,64,RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY,2));
    assert(c.events[0].ordinal==1 && c.events[1].ordinal==2);
    /* Capacity failure poisons the whole block, never exposing a prefix. */
    ric_midi_seq_event_cursor_init(&c);
    for (uint32_t i=0;i<RIC_MIDI_SEQ_EVENT_CAPACITY;i++)
        assert(ric_midi_seq_event_cursor_push(&c,i,64,RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY,(uint8_t)i));
    assert(!ric_midi_seq_event_cursor_push(&c,0,64,RIC_MIDI_SEQ_EVENT_STEP_BOUNDARY,0));
    assert(c.overflow && c.count==0);
    puts("MIDI SEQUENCER EVENT CURSOR: PASS");
    return 0;
}
