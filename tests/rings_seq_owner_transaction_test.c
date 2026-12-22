#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_seq_owner_transaction.h"

int main(void)
{
    ric_rings_event_transaction_t tx;
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action;
    ric_rings_seq_owner_state_t state;
    ric_rings_seq_owner_plan_t plan;
    const uint8_t first[] = {60u,64u,67u};
    const uint8_t slide[] = {64u,67u,71u};
    uint32_t count=0u;

    ric_rings_event_transaction_init(&tx,32u);
    ric_rings_seq_owner_state_init(&state);
    assert(ric_rings_seq_owner_plan(&state,RIC_RINGS_SEQ_TRANSITION_NOTE,
        7u,first,3u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_apply(&state,RIC_RINGS_SEQ_TRANSITION_NOTE,
        7u,first,3u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx,3u,&plan,96u));
    assert(tx.sequencer.count==1u);
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx,&cursor);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.kind==RIC_RINGS_ACTION_NOTE_GROUP);
    assert(action.sample_offset==3u && action.group.owner_id==7u);
    assert(action.group.kind==RIC_RINGS_NOTE_ON && action.group.note_count==3u);
    assert(action.group.notes[0]==60u && action.group.notes[1]==64u &&
           action.group.notes[2]==67u);
    assert(!ric_rings_event_transaction_next(&tx,&cursor,&action));

    ric_rings_event_transaction_init(&tx,32u);
    assert(ric_rings_seq_owner_plan(&state,RIC_RINGS_SEQ_TRANSITION_SLIDE,
        7u,slide,3u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_apply(&state,RIC_RINGS_SEQ_TRANSITION_SLIDE,
        7u,slide,3u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx,9u,&plan,100u));
    assert(tx.sequencer.count==2u);
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx,&cursor);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.group.kind==RIC_RINGS_NOTE_ON && action.group.owner_id==7u);
    assert(action.group.note_count==3u && action.group.notes[0]==64u &&
           action.group.notes[1]==67u && action.group.notes[2]==71u);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.group.kind==RIC_RINGS_NOTE_OFF && action.group.owner_id==7u);
    assert(action.group.note_count==1u && action.group.notes[0]==60u);
    assert(!ric_rings_event_transaction_next(&tx,&cursor,&action));

    ric_rings_event_transaction_init(&tx,32u);
    assert(ric_rings_seq_owner_plan(&state,RIC_RINGS_SEQ_TRANSITION_RATCHET,
        7u,slide,3u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx,14u,&plan,100u));
    assert(tx.sequencer.count==1u);
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx,&cursor);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.group.kind==RIC_RINGS_NOTE_RETRIGGER);
    assert(action.group.owner_id==7u && action.sample_offset==14u);
    assert(action.group.note_count==3u && action.group.notes[2]==71u);
    assert(!ric_rings_event_transaction_next(&tx,&cursor,&action));

    /* TIE is an intentional empty transition. */
    ric_rings_event_transaction_init(&tx,32u);
    assert(ric_rings_seq_owner_plan(&state,RIC_RINGS_SEQ_TRANSITION_TIE,
        0u,0,0u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx,0u,&plan,100u));
    assert(tx.sequencer.count==0u && ric_rings_event_transaction_validate(&tx));

    /* RELEASE is one complete OFF group for the saved chord. */
    ric_rings_event_transaction_init(&tx,32u);
    assert(ric_rings_seq_owner_plan(&state,RIC_RINGS_SEQ_TRANSITION_RELEASE,
        0u,0,0u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx,18u,&plan,100u));
    assert(tx.sequencer.count==1u && ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx,&cursor);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.group.kind==RIC_RINGS_NOTE_OFF && action.group.note_count==3u);
    assert(action.group.notes[0]==64u && action.group.notes[1]==67u &&
           action.group.notes[2]==71u);
    assert(!ric_rings_event_transaction_next(&tx,&cursor,&action));

    ric_rings_event_transaction_init(&tx,32u);
    plan.ops[0].owner_id=0u;
    assert(!ric_rings_seq_owner_stage_plan(&tx,0u,&plan,100u));
    assert(tx.sequencer.count==0u);

    /* Combined adapter commits owner state only after all groups fit. */
    {
        ric_rings_seq_owner_state_t atomic_state;
        ric_rings_note_group_t filler;
        uint8_t single=48u;
        uint32_t i;
        ric_rings_seq_owner_state_init(&atomic_state);
        ric_rings_event_transaction_init(&tx,32u);
        assert(ric_rings_seq_owner_transition_stage(&tx,&atomic_state,
            RIC_RINGS_SEQ_TRANSITION_NOTE,21u,first,3u,2u,96u));
        assert(atomic_state.owner_id==21u && atomic_state.count==3u);
        ric_rings_event_transaction_init(&tx,32u);
        assert(ric_rings_seq_owner_transition_stage(&tx,&atomic_state,
            RIC_RINGS_SEQ_TRANSITION_NOTE,22u,slide,3u,4u,96u));
        assert(atomic_state.owner_id==22u && atomic_state.count==3u);
        ric_rings_event_transaction_init(&tx,32u);
        assert(ric_rings_note_group_build(&filler,32u,0u,RIC_RINGS_NOTE_ON,
            RIC_RINGS_NOTE_SOURCE_SEQUENCER,99u,80u,&single,1u));
        for(i=0u;i<RIC_RINGS_SEQ_GROUP_CAPACITY-1u;i++)
            assert(ric_rings_event_push_sequencer(&tx,&filler));
        {
            ric_rings_seq_owner_state_t before=atomic_state;
            assert(!ric_rings_seq_owner_transition_stage(&tx,&atomic_state,
                RIC_RINGS_SEQ_TRANSITION_NOTE,23u,first,3u,5u,100u));
            assert(tx.failed_closed && tx.release_all);
            assert(atomic_state.owner_id==before.owner_id &&
                   atomic_state.count==before.count &&
                   atomic_state.notes[0]==before.notes[0]);
        }
    }

    puts("Rings sequencer owner transaction adapter: PASS");
    return 0;
}
