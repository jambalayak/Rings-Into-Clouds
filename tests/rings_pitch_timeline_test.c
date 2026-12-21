#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "firmware/src/rings_pitch_timeline.h"

static ric_rings_note_group_t make_group(uint16_t offset, uint8_t kind,
    uint8_t source, uint16_t owner, uint8_t note)
{
    ric_rings_note_group_t g = {0};
    g.sample_offset=offset; g.kind=kind; g.source=source;
    g.owner_id=owner; g.note_count=1u; g.velocity=kind==RIC_RINGS_NOTE_OFF?0u:100u;
    g.notes[0]=note; return g;
}

int main(void)
{
    ric_rings_event_transaction_t tx = {0};
    ric_rings_pitch_reducer_t state, before;
    ric_rings_pitch_timeline_t timeline, untouched;
    ric_rings_note_group_t g;
    ric_rings_midi_bulk_release_t bulk;
    uint8_t mask[16];

    ric_rings_pitch_reducer_init(&state);
    ric_rings_event_transaction_init(&tx,64u);
    g=make_group(8u,RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_MIDI,
        ric_rings_midi_owner_id(0u,60u),60u);
    assert(ric_rings_event_push_midi(&tx,&g));
    g=make_group(8u,RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_KEYBOARD,2u,67u);
    assert(ric_rings_event_push_keyboard(&tx,&g));
    g=make_group(20u,RIC_RINGS_NOTE_OFF,RIC_RINGS_NOTE_SOURCE_KEYBOARD,2u,67u);
    assert(ric_rings_event_push_keyboard(&tx,&g));
    assert(ric_rings_event_push_strum(&tx,8u,RIC_RINGS_STRUM_T1));
    assert(ric_rings_event_transaction_validate(&tx));

    assert(ric_rings_pitch_timeline_build(&tx,&state,&timeline));
    assert(timeline.block_samples==64u && timeline.count==4u);
    /* Same-offset order: keyboard first, MIDI next, then strum. */
    assert(timeline.events[0].sample_offset==8u);
    assert(timeline.events[0].pitch.note==67u);
    assert(timeline.events[1].sample_offset==8u);
    assert(timeline.events[1].pitch.note==60u);
    assert(timeline.events[2].action_kind==RIC_RINGS_ACTION_STRUM);
    assert(timeline.events[2].trigger_mask==RIC_RINGS_STRUM_T1);
    assert(timeline.events[2].pitch.note==60u);
    assert(timeline.events[3].sample_offset==20u);
    assert(!state.overflow && state.count==1u && state.selected.note==60u);

    /* Ordered channel release is reduced at its actual sample offset. */
    ric_rings_event_transaction_init(&tx,64u);
    ric_rings_midi_owner_mask_clear(mask);
    assert(ric_rings_midi_owner_mask_set(mask,60u));
    assert(ric_rings_midi_bulk_release_build(&bulk,64u,31u,0u,mask));
    assert(ric_rings_event_push_midi_bulk_release(&tx,&bulk));
    assert(ric_rings_event_transaction_validate(&tx));
    assert(ric_rings_pitch_timeline_build(&tx,&state,&timeline));
    assert(timeline.count==1u && timeline.events[0].sample_offset==31u);
    assert(!timeline.events[0].pitch.valid && state.count==0u);

    /* A transaction with block-start RELEASE-ALL precedes later note events. */
    ric_rings_event_transaction_init(&tx,64u);
    g=make_group(4u,RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_SEQUENCER,4u,72u);
    assert(ric_rings_event_push_sequencer(&tx,&g));
    ric_rings_event_request_release_all(&tx);
    assert(ric_rings_event_transaction_validate(&tx));
    assert(ric_rings_pitch_timeline_build(&tx,&state,&timeline));
    assert(timeline.count==2u);
    assert(timeline.events[0].action_kind==RIC_RINGS_ACTION_RELEASE_ALL);
    assert(timeline.events[1].pitch.valid && timeline.events[1].pitch.note==72u);

    /* Invalid transaction rejection leaves both caller objects untouched. */
    before=state;
    memset(&untouched,0x5a,sizeof(untouched));
    timeline=untouched;
    tx.validated=0u;
    assert(!ric_rings_pitch_timeline_build(&tx,&state,&timeline));
    assert(memcmp(&state,&before,sizeof(state))==0);
    assert(memcmp(&timeline,&untouched,sizeof(timeline))==0);
    puts("Rings pitch timeline tests passed");
    return 0;
}
