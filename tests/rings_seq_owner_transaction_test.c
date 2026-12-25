#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_seq_owner_transaction.h"
#include "rings_seq_event_producer.h"

int main(void)
{
    ric_rings_event_transaction_t tx;
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action;
    ric_rings_seq_owner_state_t state;
    ric_rings_seq_owner_plan_t plan;
    const uint8_t first[] = {60u,64u,67u};
    const uint8_t slide[] = {64u,67u,71u};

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
    assert(tx.sequencer.count==1u);
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx,&cursor);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.group.kind==RIC_RINGS_NOTE_CHORD_SLIDE && action.group.owner_id==7u);
    assert(action.group.note_count==3u && action.group.notes[0]==64u &&
           action.group.notes[1]==67u && action.group.notes[2]==71u);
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

    /* The largest canonical plan contains eight lane operations but only
     * two groups. A malformed third group or legacy partial release must
     * be rejected before touching the destination transaction. */
    {
        ric_rings_seq_owner_state_t held;
        const uint8_t old_four[]={48u,52u,55u,59u};
        const uint8_t new_four[]={60u,64u,67u,71u};
        ric_rings_seq_owner_state_init(&held);
        ric_rings_event_transaction_init(&tx,32u);
        assert(ric_rings_seq_owner_transition_stage(&tx,&held,
            RIC_RINGS_SEQ_TRANSITION_NOTE,8u,old_four,4u,1u,96u));
        assert(ric_rings_seq_owner_plan(&held,RIC_RINGS_SEQ_TRANSITION_NOTE,
            9u,new_four,4u,&plan)==RIC_RINGS_SEQ_OWNER_OK);
        assert(plan.count==8u);
        assert(ric_rings_seq_owner_stage_plan(&tx,2u,&plan,100u));
        assert(tx.sequencer.count==3u &&
            tx.sequencer.groups[1].kind==RIC_RINGS_NOTE_OFF &&
            tx.sequencer.groups[1].note_count==4u &&
            tx.sequencer.groups[2].kind==RIC_RINGS_NOTE_ON &&
            tx.sequencer.groups[2].note_count==4u);
        assert(ric_rings_event_transaction_validate(&tx));

        plan.count=3u;
        plan.ops[0]=(ric_rings_seq_owner_op_t){8u,RIC_RINGS_SEQ_OWNER_OFF,48u};
        plan.ops[1]=(ric_rings_seq_owner_op_t){9u,RIC_RINGS_SEQ_OWNER_ON,60u};
        plan.ops[2]=(ric_rings_seq_owner_op_t){10u,RIC_RINGS_SEQ_OWNER_ON,72u};
        assert(!ric_rings_seq_owner_stage_plan(&tx,3u,&plan,100u));
        assert(tx.sequencer.count==3u && tx.validated && !tx.failed_closed);
        plan.count=2u;
        plan.ops[0]=(ric_rings_seq_owner_op_t){8u,RIC_RINGS_SEQ_OWNER_ON,60u};
        plan.ops[1]=(ric_rings_seq_owner_op_t){8u,RIC_RINGS_SEQ_OWNER_OFF,48u};
        assert(!ric_rings_seq_owner_stage_plan(&tx,3u,&plan,100u));
        assert(tx.sequencer.count==3u && tx.validated && !tx.failed_closed);
        plan.ops[0].kind=RIC_RINGS_SEQ_OWNER_OFF;
        plan.ops[1].kind=RIC_RINGS_SEQ_OWNER_ON;
        assert(!ric_rings_seq_owner_stage_plan(&tx,3u,&plan,100u));
        assert(tx.sequencer.count==3u && tx.validated && !tx.failed_closed);
    }

    /* Ordinary new NOTE: complete OFF then fresh ON
     * at the same sample, with no duplicate live owner acquisition. */
    {
        ric_rings_seq_event_producer_t producer;
        uint16_t old_owner;
        ric_rings_seq_event_producer_init(&producer);
        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_NOTE,first,3u,2u,96u));
        old_owner=producer.owner.owner_id;
        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_NOTE,slide,3u,17u,100u));
        assert(producer.owner.owner_id!=old_owner);
        assert(tx.sequencer.count==2u);
        assert(ric_rings_event_transaction_validate(&tx));
        ric_rings_event_cursor_init(&tx,&cursor);
        assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
        assert(action.group.kind==RIC_RINGS_NOTE_OFF &&
               action.group.owner_id==old_owner && action.sample_offset==17u &&
               action.group.note_count==3u);
        assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
        assert(action.group.kind==RIC_RINGS_NOTE_ON &&
               action.group.owner_id==producer.owner.owner_id &&
               action.sample_offset==17u && action.group.note_count==3u);
        assert(!ric_rings_event_transaction_next(&tx,&cursor,&action));
    }

    /* Exercise the same slide policy called by production seq.c. */
    {
        ric_rings_seq_event_producer_t p;
        ric_rings_owner_allocator_t ids;
        const uint8_t reordered[]={67u,60u,64u};
        const uint8_t one=72u, next=74u;
        uint16_t old;
        ric_rings_seq_event_producer_init(&p);
        ric_rings_owner_allocator_init(&ids);
        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage_live(&tx,&p,&ids,
            RIC_RINGS_SEQ_TRANSITION_NOTE,first,3u,1u,96u));
        old=p.owner.owner_id;
        assert(ric_rings_seq_event_producer_stage_live(&tx,&p,&ids,
            RIC_RINGS_SEQ_TRANSITION_SLIDE,reordered,3u,2u,96u));
        assert(tx.sequencer.count==1u && p.owner.owner_id==old && ids.last==old);
        assert(p.owner.notes[0]==67u && p.owner.notes[1]==60u && p.owner.notes[2]==64u);
        assert(ric_rings_seq_event_producer_stage_live(&tx,&p,&ids,
            RIC_RINGS_SEQ_TRANSITION_RATCHET,reordered,3u,2u,96u));
        assert(tx.sequencer.count==2u && tx.sequencer.groups[1].kind==RIC_RINGS_NOTE_RETRIGGER);
        assert(p.owner.owner_id==old && ids.last==old);
        assert(ric_rings_seq_event_producer_stage_live(&tx,&p,&ids,
            RIC_RINGS_SEQ_TRANSITION_SLIDE,slide,3u,3u,96u));
        assert(tx.sequencer.count==3u && p.owner.owner_id==old);
        assert(tx.sequencer.groups[2].kind==RIC_RINGS_NOTE_CHORD_SLIDE);
        assert(tx.sequencer.groups[2].sample_offset==3u);
        assert(ric_rings_event_transaction_validate(&tx));
        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage_live(&tx,&p,&ids,
            RIC_RINGS_SEQ_TRANSITION_SLIDE,&one,1u,4u,96u));
        old=p.owner.owner_id;
        assert(ric_rings_seq_event_producer_stage_live(&tx,&p,&ids,
            RIC_RINGS_SEQ_TRANSITION_SLIDE,&next,1u,5u,96u));
        assert(tx.sequencer.count==2u && p.owner.owner_id==old &&
               tx.sequencer.groups[1].kind==RIC_RINGS_NOTE_PITCH &&
               tx.sequencer.groups[1].notes[0]==next);
        assert(!ric_rings_seq_event_producer_stage_live(&tx,&p,&ids,
            RIC_RINGS_SEQ_TRANSITION_SLIDE,&next,1u,64u,96u));
        assert(ric_rings_event_transaction_validate(&tx));
    }

    /* A full queue must not advance either the held chord or shared ID.
     * A silent reorder, however, needs no event slot. */
    {
        ric_rings_seq_event_producer_t p;
        ric_rings_owner_allocator_t ids;
        ric_rings_note_group_t filler;
        const uint8_t reordered[]={67u,60u,64u};
        uint8_t single=48u;
        uint32_t i;
        ric_rings_seq_event_producer_init(&p);
        ric_rings_owner_allocator_init(&ids);
        ric_rings_event_transaction_init(&tx,32u);
        assert(ric_rings_seq_event_producer_stage_live(&tx,&p,&ids,
            RIC_RINGS_SEQ_TRANSITION_NOTE,first,3u,1u,96u));
        ric_rings_event_transaction_init(&tx,32u);
        assert(ric_rings_note_group_build(&filler,32u,0u,RIC_RINGS_NOTE_ON,
            RIC_RINGS_NOTE_SOURCE_SEQUENCER,99u,80u,&single,1u));
        for(i=0u;i<RIC_RINGS_SEQ_GROUP_CAPACITY;i++)
            assert(ric_rings_event_push_sequencer(&tx,&filler));
        assert(ric_rings_seq_event_producer_stage_live(&tx,&p,&ids,
            RIC_RINGS_SEQ_TRANSITION_SLIDE,reordered,3u,2u,96u));
        assert(tx.sequencer.count==RIC_RINGS_SEQ_GROUP_CAPACITY);
        assert(!ric_rings_seq_event_producer_stage_live(&tx,&p,&ids,
            RIC_RINGS_SEQ_TRANSITION_SLIDE,slide,3u,3u,96u));
        assert(tx.failed_closed && tx.release_all && ids.last==1u);
        assert(p.owner.owner_id==1u && p.owner.count==3u &&
            p.owner.notes[0]==67u && p.owner.notes[1]==60u && p.owner.notes[2]==64u);
    }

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

    /* Production-facing stateful producer: allocate on NOTE, retain through
     * SLIDE/RETRIGGER/TIE, and release the exact saved chord. */
    {
        ric_rings_seq_event_producer_t producer;
        uint16_t owner_id;
        const uint8_t next_chord[] = {64u,67u,71u};
        ric_rings_seq_event_producer_init(&producer);
        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_NOTE,first,3u,4u,96u));
        owner_id=producer.owner.owner_id;
        assert(owner_id==1u && producer.owner.count==3u);
        assert(ric_rings_event_transaction_validate(&tx));

        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_SLIDE,next_chord,3u,12u,100u));
        assert(producer.owner.owner_id==owner_id &&
               producer.owner.count==3u && producer.owner.notes[2]==71u);
        assert(tx.sequencer.count==1u && tx.sequencer.groups[0].kind==RIC_RINGS_NOTE_CHORD_SLIDE);
        assert(ric_rings_event_transaction_validate(&tx));

        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_RATCHET,next_chord,3u,20u,110u));
        assert(producer.owner.owner_id==owner_id);
        assert(ric_rings_event_transaction_validate(&tx));

        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_TIE,0,0u,0u,100u));
        assert(producer.owner.owner_id==owner_id &&
               producer.owner.notes[0]==64u);
        assert(ric_rings_event_transaction_validate(&tx));

        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_RELEASE,0,0u,31u,0u));
        assert(!producer.owner.owner_id && !producer.owner.count);
        assert(ric_rings_event_transaction_validate(&tx));

        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_NOTE,slide,3u,2u,90u));
        assert(producer.owner.owner_id==2u);

        /* Capacity failure is atomic for both the owner snapshot and ID
         * allocator: the next successful NOTE still receives ID 3. */
        ric_rings_event_transaction_init(&tx,64u);
        {
            ric_rings_note_group_t filler;
            uint8_t one=48u;
            uint32_t k;
            assert(ric_rings_note_group_build(&filler,64u,0u,
                RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_SEQUENCER,
                99u,80u,&one,1u));
            for(k=0u;k<RIC_RINGS_SEQ_GROUP_CAPACITY-1u;k++)
                assert(ric_rings_event_push_sequencer(&tx,&filler));
            assert(!ric_rings_seq_event_producer_stage(&tx,&producer,
                RIC_RINGS_SEQ_TRANSITION_NOTE,first,3u,3u,96u));
            assert(producer.owner.owner_id==2u &&
                   producer.allocator.last==2u);
        }
        ric_rings_seq_event_producer_init(&producer);
        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_NOTE,first,3u,4u,96u));
        assert(producer.owner.owner_id==1u);
    }
    /* Standard sequencer and Marbles retain independent active-owner
     * snapshots but allocate from the same sequencer-source ID namespace. */
    {
        ric_rings_seq_event_producer_t standard, marbles;
        ric_rings_owner_allocator_t shared;
        ric_rings_seq_event_producer_init(&standard);
        ric_rings_seq_event_producer_init(&marbles);
        ric_rings_owner_allocator_init(&shared);

        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage_shared(&tx,&marbles,
            &shared,RIC_RINGS_SEQ_TRANSITION_NOTE,first,3u,1u,96u));
        assert(marbles.owner.owner_id==1u && shared.last==1u);
        assert(ric_rings_event_transaction_validate(&tx));

        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage_shared(&tx,&standard,
            &shared,RIC_RINGS_SEQ_TRANSITION_NOTE,slide,3u,2u,96u));
        assert(standard.owner.owner_id==2u && marbles.owner.owner_id==1u &&
               shared.last==2u);
        assert(ric_rings_event_transaction_validate(&tx));

        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage_shared(&tx,&standard,
            &shared,RIC_RINGS_SEQ_TRANSITION_SLIDE,first,3u,3u,96u));
        assert(standard.owner.owner_id==2u && shared.last==2u);
        assert(ric_rings_event_transaction_validate(&tx));

        /* A failed shared-allocator stage cannot consume an identity. */
        ric_rings_event_transaction_init(&tx,64u);
        {
            ric_rings_note_group_t filler;
            uint8_t one=48u;
            uint32_t k;
            assert(ric_rings_note_group_build(&filler,64u,0u,
                RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_SEQUENCER,
                99u,80u,&one,1u));
            for(k=0u;k<RIC_RINGS_SEQ_GROUP_CAPACITY-1u;k++)
                assert(ric_rings_event_push_sequencer(&tx,&filler));
            assert(!ric_rings_seq_event_producer_stage_shared(&tx,&standard,
                &shared,RIC_RINGS_SEQ_TRANSITION_NOTE,first,3u,4u,96u));
            assert(standard.owner.owner_id==2u && shared.last==2u);
        }
    }
    {
        ric_rings_seq_event_producer_t producer;
        ric_rings_seq_event_producer_init(&producer);
        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_seq_event_producer_stage_pitch(&tx,&producer,60u,2u));
        assert(tx.sequencer.count==0u && !producer.owner.owner_id);
        uint8_t one=60u;
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_NOTE,&one,1u,3u,96u));
        const uint16_t owner=producer.owner.owner_id;
        const uint16_t allocator_last=producer.allocator.last;
        assert(ric_rings_seq_event_producer_stage_pitch(&tx,&producer,67u,7u));
        assert(tx.sequencer.count==2u && tx.sequencer.groups[1].kind==RIC_RINGS_NOTE_PITCH &&
               tx.sequencer.groups[1].owner_id==owner &&
               tx.sequencer.groups[1].sample_offset==7u &&
               tx.sequencer.groups[1].velocity==0u &&
               tx.sequencer.groups[1].notes[0]==67u);
        assert(producer.owner.owner_id==owner && producer.owner.notes[0]==67u &&
               producer.allocator.last==allocator_last);
        assert(ric_rings_seq_event_producer_stage_pitch(&tx,&producer,67u,8u));
        assert(tx.sequencer.count==2u); /* unchanged pitch emits nothing */
        one=67u;
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_RATCHET,&one,1u,7u,96u));
        assert(tx.sequencer.groups[2].kind==RIC_RINGS_NOTE_RETRIGGER);
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_RELEASE,0,0u,12u,0u));
        assert(tx.sequencer.groups[3].kind==RIC_RINGS_NOTE_OFF &&
               tx.sequencer.groups[3].notes[0]==67u);
        assert(ric_rings_seq_event_producer_stage_pitch(&tx,&producer,72u,13u));
        assert(tx.sequencer.count==4u && !producer.owner.owner_id);
        assert(ric_rings_event_transaction_validate(&tx));

        ric_rings_event_transaction_init(&tx,64u);
        one=60u;
        assert(ric_rings_seq_event_producer_stage(&tx,&producer,
            RIC_RINGS_SEQ_TRANSITION_NOTE,&one,1u,3u,96u));
        assert(!ric_rings_seq_event_producer_stage_pitch(&tx,&producer,67u,64u));
        assert(producer.owner.notes[0]==60u);
        {
            ric_rings_note_group_t filler=tx.sequencer.groups[0];
            uint32_t k;
            for(k=tx.sequencer.count;k<RIC_RINGS_SEQ_GROUP_CAPACITY;k++)
                assert(ric_rings_event_push_sequencer(&tx,&filler));
            assert(!ric_rings_seq_event_producer_stage_pitch(&tx,&producer,67u,7u));
            assert(producer.owner.notes[0]==60u && tx.failed_closed);
        }
        ric_rings_seq_event_producer_init(&producer);
        ric_rings_event_transaction_init(&tx,64u);
        {
            const uint8_t two[2]={60u,64u};
            assert(ric_rings_seq_event_producer_stage(&tx,&producer,
                RIC_RINGS_SEQ_TRANSITION_NOTE,two,2u,3u,96u));
            assert(!ric_rings_seq_event_producer_stage_pitch(&tx,&producer,67u,7u));
            assert(producer.owner.count==2u && producer.owner.notes[0]==60u &&
                   tx.sequencer.count==1u);
        }
    }
    puts("Rings sequencer owner transaction adapter: PASS");
    return 0;
}
