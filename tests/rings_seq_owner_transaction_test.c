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
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx,&cursor);
    while(ric_rings_event_transaction_next(&tx,&cursor,&action)) {
        assert(action.kind==RIC_RINGS_ACTION_NOTE_GROUP);
        assert(action.sample_offset==3u && action.group.owner_id==7u);
        assert(action.group.kind==RIC_RINGS_NOTE_ON);
        ++count;
    }
    assert(count==3u);

    ric_rings_event_transaction_init(&tx,32u);
    assert(ric_rings_seq_owner_plan(&state,RIC_RINGS_SEQ_TRANSITION_SLIDE,
        7u,slide,3u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_apply(&state,RIC_RINGS_SEQ_TRANSITION_SLIDE,
        7u,slide,3u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx,9u,&plan,100u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx,&cursor);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.group.kind==RIC_RINGS_NOTE_ON && action.group.notes[0]==64u);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.group.kind==RIC_RINGS_NOTE_ON && action.group.notes[0]==67u);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.group.kind==RIC_RINGS_NOTE_ON && action.group.notes[0]==71u);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.group.kind==RIC_RINGS_NOTE_OFF && action.group.notes[0]==60u);
    assert(!ric_rings_event_transaction_next(&tx,&cursor,&action));

    ric_rings_event_transaction_init(&tx,32u);
    assert(ric_rings_seq_owner_plan(&state,RIC_RINGS_SEQ_TRANSITION_RATCHET,
        7u,slide,3u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx,14u,&plan,100u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx,&cursor);
    while(ric_rings_event_transaction_next(&tx,&cursor,&action)) {
        assert(action.group.kind==RIC_RINGS_NOTE_RETRIGGER);
        assert(action.group.owner_id==7u && action.sample_offset==14u);
        ++count;
    }
    assert(count==6u);

    ric_rings_event_transaction_init(&tx,32u);
    plan.ops[0].owner_id=0u;
    assert(!ric_rings_seq_owner_stage_plan(&tx,0u,&plan,100u));
    assert(tx.sequencer.count==0u);
    puts("Rings sequencer owner transaction adapter: PASS");
    return 0;
}
