#include <assert.h>
#include <stdio.h>
#include "firmware/src/rings_seq_owner_dispatch.h"

int main(void)
{
    ric_rings_event_transaction_t tx;
    ric_rings_seq_owner_state_t state;
    uint8_t chord_a[3] = {60u,64u,67u};
    uint8_t chord_b[3] = {60u,65u,69u};
    uint8_t one[1] = {72u};
    uint16_t owner;
    ric_rings_event_transaction_init(&tx, 64u);
    ric_rings_seq_owner_state_init(&state);

    assert(ric_rings_seq_owner_dispatch(&tx,&state,RIC_RINGS_SEQ_TRANSITION_NOTE,
        10u,chord_a,3u,5u,100u));
    assert(state.owner_id==10u && state.count==3u);
    assert(tx.sequencer.count==3u);
    assert(tx.sequencer.groups[0].sample_offset==5u);
    assert(tx.sequencer.groups[0].owner_id==10u);
    assert(tx.sequencer.groups[0].source==RIC_RINGS_NOTE_SOURCE_SEQUENCER);
    assert(tx.sequencer.groups[0].kind==RIC_RINGS_NOTE_ON);
    assert(tx.sequencer.groups[0].note_count==1u);
    assert(tx.sequencer.groups[0].notes[0]==60u);
    assert(tx.sequencer.groups[2].notes[0]==67u);

    /* Slide preserves the owner for common notes and removes only old-only
     * pitches. The planner emits ON-new then OFF-old-only in that order. */
    assert(ric_rings_seq_owner_dispatch(&tx,&state,RIC_RINGS_SEQ_TRANSITION_SLIDE,
        10u,chord_b,3u,17u,96u));
    assert(state.owner_id==10u && state.count==3u);
    assert(state.notes[0]==60u && state.notes[1]==65u && state.notes[2]==69u);
    assert(tx.sequencer.count==8u);
    assert(tx.sequencer.groups[3].sample_offset==17u);
    assert(tx.sequencer.groups[3].kind==RIC_RINGS_NOTE_ON);
    assert(tx.sequencer.groups[3].owner_id==10u);
    assert(tx.sequencer.groups[3].notes[0]==60u);
    assert(tx.sequencer.groups[6].kind==RIC_RINGS_NOTE_OFF);
    assert(tx.sequencer.groups[6].notes[0]==64u);
    assert(tx.sequencer.groups[7].kind==RIC_RINGS_NOTE_OFF);
    assert(tx.sequencer.groups[7].notes[0]==67u);
    owner=state.owner_id;

    assert(ric_rings_seq_owner_dispatch(&tx,&state,RIC_RINGS_SEQ_TRANSITION_TIE,
        0u,0,0u,24u,0u));
    assert(state.owner_id==owner && state.count==3u);
    assert(tx.sequencer.count==8u); /* TIE adds no note operations. */

    assert(ric_rings_seq_owner_dispatch(&tx,&state,RIC_RINGS_SEQ_TRANSITION_RATCHET,
        owner,chord_b,3u,31u,110u));
    assert(state.owner_id==owner && state.count==3u);
    assert(tx.sequencer.count==11u);
    assert(tx.sequencer.groups[8].sample_offset==31u);
    assert(tx.sequencer.groups[8].kind==RIC_RINGS_NOTE_RETRIGGER);
    assert(tx.sequencer.groups[8].owner_id==owner);
    assert(tx.sequencer.groups[8].notes[0]==60u);

    /* Invalid offset must leave both the persistent state and staged lane
     * byte-for-byte unchanged. */
    {
        ric_rings_seq_owner_state_t before=state;
        ric_rings_seq_group_lane_t lane=tx.sequencer;
        tx.validated=1u;
        assert(!ric_rings_seq_owner_dispatch(&tx,&state,RIC_RINGS_SEQ_TRANSITION_NOTE,
            11u,one,1u,64u,90u));
        assert(state.owner_id==before.owner_id && state.count==before.count);
        assert(tx.sequencer.count==lane.count && tx.sequencer.overflow==lane.overflow);
        assert(tx.validated==1u);
    }

    assert(ric_rings_seq_owner_dispatch(&tx,&state,RIC_RINGS_SEQ_TRANSITION_RELEASE,
        0u,0,0u,40u,0u));
    assert(state.owner_id==0u && state.count==0u);
    assert(tx.sequencer.count==14u);
    assert(tx.sequencer.groups[11].sample_offset==40u);
    assert(tx.sequencer.groups[11].kind==RIC_RINGS_NOTE_OFF);
    assert(tx.sequencer.groups[13].notes[0]==69u);

    /* A whole chord must be rejected before lane mutation when the remaining
     * capacity cannot hold every operation. */
    {
        uint32_t i;
        ric_rings_event_transaction_init(&tx, 64u);
        ric_rings_seq_owner_state_init(&state);
        tx.sequencer.count=(uint8_t)(RIC_RINGS_SEQ_GROUP_CAPACITY-2u);
        for(i=0u;i<tx.sequencer.count;i++) {
            ric_rings_note_group_t *g=&tx.sequencer.groups[i];
            g->sample_offset=1u;
            g->owner_id=1u;
            g->kind=RIC_RINGS_NOTE_ON;
            g->source=RIC_RINGS_NOTE_SOURCE_SEQUENCER;
            g->note_count=1u;
            g->velocity=100u;
            g->notes[0]=48u;
        }
        assert(!ric_rings_seq_owner_dispatch(&tx,&state,RIC_RINGS_SEQ_TRANSITION_NOTE,
            12u,chord_a,3u,8u,100u));
        assert(state.owner_id==0u && state.count==0u);
        assert(tx.sequencer.count==RIC_RINGS_SEQ_GROUP_CAPACITY-2u);
        assert(tx.sequencer.groups[0].owner_id==1u);
        assert(tx.sequencer.groups[tx.sequencer.count-1u].notes[0]==48u);
    }

    puts("Rings sequencer owner dispatch: PASS");
    return 0;
}
