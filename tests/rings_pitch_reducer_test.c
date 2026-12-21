#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "firmware/src/rings_pitch_reducer.h"

static ric_rings_note_group_t group(uint8_t kind, uint8_t source,
    uint16_t owner, uint8_t note, uint8_t velocity)
{
    ric_rings_note_group_t g = {0};
    g.sample_offset = 0u; g.owner_id = owner; g.kind = kind;
    g.source = source; g.note_count = 1u; g.velocity = velocity;
    g.notes[0] = note; return g;
}

int main(void)
{
    ric_rings_pitch_reducer_t s;
    ric_rings_pitch_result_t r;
    ric_rings_note_group_t g;
    ric_rings_midi_bulk_release_t bulk;
    uint8_t mask[16];
    ric_rings_pitch_reducer_init(&s);

    /* Newest active owner wins; release reveals the previous owner. */
    g=group(RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_MIDI,1,60,100);
    assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    assert(r.valid && r.note==60 && r.articulate);
    g=group(RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_KEYBOARD,2,67,90);
    assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    assert(r.note==67 && r.pitch_changed && r.articulate);
    g=group(RIC_RINGS_NOTE_OFF,RIC_RINGS_NOTE_SOURCE_KEYBOARD,2,67,0);
    assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    assert(r.valid && r.note==60 && r.pitch_changed && !r.articulate);

    /* Same pitch can have independent owners; first release retains it. */
    g=group(RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_KEYBOARD,3,60,80);
    assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    assert(r.note==60 && r.selection_changed);
    g=group(RIC_RINGS_NOTE_OFF,RIC_RINGS_NOTE_SOURCE_MIDI,1,60,0);
    assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    assert(r.note==60 && r.valid);

    /* A chord is represented by one owner; highest member wins its age tie. */
    g=group(RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,9,48,100);
    g.note_count=3; g.notes[1]=55; g.notes[2]=64;
    assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    assert(r.note==64 && r.articulate);
    g.kind=RIC_RINGS_NOTE_OFF; g.velocity=0;
    assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    assert(r.note==60 && r.valid);

    /* Retrigger only articulates an existing owner and changes recency. */
    g=group(RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_MIDI,
        ric_rings_midi_owner_id(0,72),72,90);
    assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    g.kind=RIC_RINGS_NOTE_RETRIGGER;
    assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    assert(r.note==72 && r.articulate);
    g=group(RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_MIDI,
        ric_rings_midi_owner_id(1,72),72,85);
    assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));

    /* Channel-scoped MIDI bulk release uses physical source-note identity
       and must not touch another channel or keyboard ownership. */
    ric_rings_midi_owner_mask_clear(mask);
    assert(ric_rings_midi_owner_mask_set(mask,72));
    assert(ric_rings_midi_bulk_release_build(&bulk,64,3,0,mask));
    assert(ric_rings_pitch_reducer_midi_release(&s,&bulk,64,&r));
    assert(r.note==72 && r.valid);
    ric_rings_midi_bulk_release_build(&bulk,64,4,1,mask);
    assert(ric_rings_pitch_reducer_midi_release(&s,&bulk,64,&r));
    assert(r.note==60 && r.valid);

    /* RELEASE-ALL clears held inputs, not the caller's DSP/tail state. */
    ric_rings_pitch_reducer_release_all(&s,&r);
    assert(!r.valid && s.count==0u && !s.overflow);

    /* Failed chord retrigger is atomic. */
    g=group(RIC_RINGS_NOTE_RETRIGGER,RIC_RINGS_NOTE_SOURCE_MIDI,44,50,100);
    g.note_count=2; g.notes[1]=51;
    assert(!ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    assert(s.count==0u);

    /* Capacity failure poisons the reducer rather than selecting a partial set. */
    ric_rings_pitch_reducer_init(&s);
    for (uint32_t i=0;i<RIC_RINGS_PITCH_OWNER_CAPACITY;i++) {
        g=group(RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_MIDI,
            (uint16_t)(i+1), (uint8_t)(i%128), 100);
        assert(ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    }
    g=group(RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_MIDI,500,80,100);
    assert(!ric_rings_pitch_reducer_apply_group(&s,&g,64,&r));
    assert(s.overflow && s.count==0u);
    puts("Rings scalar pitch reducer tests passed");
    return 0;
}
