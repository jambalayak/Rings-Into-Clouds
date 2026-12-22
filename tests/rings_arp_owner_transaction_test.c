#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_arp_owner_transaction.h"
#include "rings_arp_event_producer.h"
#include "rings_arp_event_timeline.h"

int main(void)
{
    ric_rings_event_transaction_t tx;
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action;
    const uint8_t chord[] = {48u,55u,60u,64u};
    const uint8_t invalid[] = {48u,48u};

    ric_rings_event_transaction_init(&tx, 64u);
    assert(ric_rings_arp_owner_stage_group(&tx, 5u, RIC_RINGS_NOTE_ON,
        23u, chord, 4u, 100u));
    assert(ric_rings_arp_owner_stage_group(&tx, 37u, RIC_RINGS_NOTE_OFF,
        23u, chord, 4u, 0u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_NOTE_GROUP);
    assert(action.lane == RIC_RINGS_LANE_ARP && action.sample_offset == 5u);
    assert(action.group.kind == RIC_RINGS_NOTE_ON && action.group.owner_id == 23u);
    assert(action.group.source == RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR);
    assert(action.group.note_count == 4u && action.group.notes[3] == 64u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.sample_offset == 37u && action.group.kind == RIC_RINGS_NOTE_OFF);
    assert(action.group.owner_id == 23u && action.group.velocity == 0u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    ric_rings_event_transaction_init(&tx, 64u);
    assert(ric_rings_arp_owner_stage_group(&tx, 11u, RIC_RINGS_NOTE_ON,
        24u, chord, 3u, 90u));
    assert(ric_rings_arp_owner_stage_group(&tx, 19u, RIC_RINGS_NOTE_RETRIGGER,
        24u, chord, 3u, 90u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.group.kind == RIC_RINGS_NOTE_ON && action.group.owner_id == 24u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.group.kind == RIC_RINGS_NOTE_RETRIGGER);
    assert(action.group.owner_id == 24u && action.sample_offset == 19u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    ric_rings_event_transaction_init(&tx, 64u);
    assert(!ric_rings_arp_owner_stage_group(&tx, 0u, RIC_RINGS_NOTE_ON,
        25u, invalid, 2u, 90u));
    assert(tx.arp.count == 0u && !tx.arp.overflow);
    assert(!ric_rings_arp_owner_stage_group(&tx, 64u, RIC_RINGS_NOTE_ON,
        25u, chord, 4u, 90u));
    assert(tx.arp.count == 0u && !tx.arp.overflow);
    assert(!ric_rings_arp_owner_stage_group(&tx, 0u, RIC_RINGS_NOTE_OFF,
        25u, chord, 4u, 1u));
    assert(tx.arp.count == 0u && !tx.arp.overflow);
    assert(ric_rings_event_transaction_validate(&tx));
    /* Capacity exhaustion rejects the whole ARP chord and poisons the
     * producer lane; a consumer must never observe a partial replacement. */
    ric_rings_event_transaction_init(&tx, 64u);
    {
        uint8_t single = 48u;
        ric_rings_note_group_t filler;
        uint32_t i;
        assert(ric_rings_note_group_build(&filler, 64u, 0u,
            RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
            99u, 80u, &single, 1u));
        for (i = 0u; i < RIC_RINGS_ARP_GROUP_CAPACITY; ++i)
            assert(ric_rings_event_push_arp(&tx, &filler));
        assert(!ric_rings_arp_owner_stage_group(&tx, 23u, RIC_RINGS_NOTE_ON,
            26u, chord, 4u, 100u));
        assert(tx.arp.count == 0u && tx.arp.overflow);
        assert(!ric_rings_event_transaction_validate(&tx));
        ric_rings_event_transaction_fail_closed(&tx);
        assert(tx.failed_closed && tx.release_all && tx.arp.count == 0u);
        assert(ric_rings_event_transaction_validate(&tx));
    }

    /* Stateful production-facing ARP producer retains one identity across
     * retriggers and closes the saved chord before replacing its owner. */
    {
        ric_rings_arp_event_producer_t producer;
        const uint8_t next_chord[] = {50u,57u,62u};
        uint16_t first_owner;
        ric_rings_arp_event_producer_init(&producer);
        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_arp_event_producer_on(&tx,&producer,
            5u,chord,4u,100u));
        first_owner=producer.owner_id;
        assert(first_owner==1u && producer.note_count==4u);
        assert(ric_rings_arp_event_producer_retrigger(&tx,&producer,
            11u,chord,4u,105u));
        assert(producer.owner_id==first_owner && tx.arp.count==2u);
        assert(!ric_rings_arp_event_producer_retrigger(&tx,&producer,
            12u,next_chord,3u,105u));

        assert(ric_rings_arp_event_producer_on(&tx,&producer,
            20u,next_chord,3u,110u));
        assert(producer.owner_id==2u && producer.note_count==3u);
        assert(tx.arp.count==4u);
        assert(ric_rings_arp_event_producer_off(&tx,&producer,37u));
        assert(!producer.owner_id && !producer.note_count && tx.arp.count==5u);
        assert(ric_rings_event_transaction_validate(&tx));
        ric_rings_event_cursor_init(&tx,&cursor);
        assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
        assert(action.sample_offset==5u && action.group.kind==RIC_RINGS_NOTE_ON &&
               action.group.owner_id==first_owner && action.group.note_count==4u);
        assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
        assert(action.sample_offset==11u &&
               action.group.kind==RIC_RINGS_NOTE_RETRIGGER &&
               action.group.owner_id==first_owner);
        assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
        assert(action.sample_offset==20u && action.group.kind==RIC_RINGS_NOTE_OFF &&
               action.group.owner_id==first_owner && action.group.note_count==4u);
        assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
        assert(action.sample_offset==20u && action.group.kind==RIC_RINGS_NOTE_ON &&
               action.group.owner_id==2u && action.group.note_count==3u);
        assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
        assert(action.sample_offset==37u && action.group.kind==RIC_RINGS_NOTE_OFF &&
               action.group.owner_id==2u && action.group.note_count==3u);
        assert(!ric_rings_event_transaction_next(&tx,&cursor,&action));

        /* Start a fresh chord, then prove a two-group replacement cannot
         * partially mutate either the lane or the producer's owner snapshot. */
        ric_rings_event_transaction_init(&tx,64u);
        assert(ric_rings_arp_event_producer_on(&tx,&producer,
            2u,chord,4u,100u));
        assert(producer.owner_id==3u);
        ric_rings_event_transaction_init(&tx,64u);
        {
            uint8_t one=48u;
            ric_rings_note_group_t filler;
            uint32_t k;
            assert(ric_rings_note_group_build(&filler,64u,0u,
                RIC_RINGS_NOTE_ON,RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
                99u,80u,&one,1u));
            for(k=0u;k<RIC_RINGS_ARP_GROUP_CAPACITY-1u;k++)
                assert(ric_rings_event_push_arp(&tx,&filler));
            assert(!ric_rings_arp_event_producer_on(&tx,&producer,
                3u,next_chord,3u,100u));
            assert(tx.failed_closed && producer.owner_id==3u &&
                   producer.allocator.last==3u && producer.note_count==4u);
        }
    }
    /* A failed gate-off must retain the exact saved chord and owner so a
     * later block can still release it; the failed transaction is discarded. */
    {
        ric_rings_arp_event_producer_t producer;
        uint8_t one = 48u;
        ric_rings_note_group_t filler;
        uint16_t saved_owner;
        uint32_t k;
        ric_rings_arp_event_producer_init(&producer);
        ric_rings_event_transaction_init(&tx, 64u);
        assert(ric_rings_arp_event_producer_on(&tx, &producer,
            2u, chord, 4u, 100u));
        saved_owner = producer.owner_id;
        assert(ric_rings_note_group_build(&filler, 64u, 0u,
            RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
            99u, 80u, &one, 1u));
        for (k = 0u; k + 1u < RIC_RINGS_ARP_GROUP_CAPACITY; ++k)
            assert(ric_rings_event_push_arp(&tx, &filler));
        assert(!ric_rings_arp_event_producer_off(&tx, &producer, 41u));
        assert(tx.arp.overflow && tx.arp.count == 0u);
        assert(producer.owner_id == saved_owner && producer.note_count == 4u);
        assert(producer.notes[0] == chord[0] &&
               producer.notes[1] == chord[1] &&
               producer.notes[2] == chord[2] &&
               producer.notes[3] == chord[3]);

        ric_rings_event_transaction_init(&tx, 64u);
        assert(ric_rings_arp_event_producer_off(&tx, &producer, 41u));
        assert(!producer.owner_id && !producer.note_count);
        assert(ric_rings_event_transaction_validate(&tx));
        ric_rings_event_cursor_init(&tx, &cursor);
        assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
        assert(action.lane == RIC_RINGS_LANE_ARP &&
               action.sample_offset == 41u &&
               action.group.kind == RIC_RINGS_NOTE_OFF &&
               action.group.owner_id == saved_owner &&
               action.group.note_count == 4u);
        assert(action.group.notes[0] == chord[0] &&
               action.group.notes[1] == chord[1] &&
               action.group.notes[2] == chord[2] &&
               action.group.notes[3] == chord[3]);
        assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));
    }
    /* End-to-end adapter contract: chronological phase crossings become
     * sample-offset owner transitions in one validated block transaction. */
    {
        ric_arp_timeline_crossing_t crossings[RIC_ARP_TIMELINE_MAX_CROSSINGS];
        ric_rings_arp_event_producer_t producer;
        const uint8_t first[] = {48u,55u,60u};
        const uint8_t second[] = {50u,57u,62u};
        uint32_t crossing_count = 0u, phase_after = 0u, next_index = 0u;
        uint16_t first_owner, second_owner;

        ric_rings_arp_event_producer_init(&producer);
        ric_rings_event_transaction_init(&tx, 64u);
        assert(ric_arp_timeline_collect(0u, 45u, 20u, 0u, 0u, 64u,
            0, crossings, RIC_ARP_TIMELINE_MAX_CROSSINGS,
            &crossing_count, &phase_after, &next_index));
        assert(crossing_count == 2u && phase_after == 5u && next_index == 2u);
        assert(crossings[0].sample_offset == 20u &&
               crossings[1].sample_offset == 40u);
        assert(ric_rings_arp_event_producer_on(&tx, &producer,
            crossings[0].sample_offset, first, 3u, 100u));
        first_owner = producer.owner_id;
        assert(ric_rings_arp_event_producer_on(&tx, &producer,
            crossings[1].sample_offset, second, 3u, 100u));
        second_owner = producer.owner_id;
        assert(second_owner != first_owner);
        assert(ric_rings_arp_event_producer_off(&tx, &producer, 45u));
        assert(ric_rings_event_transaction_validate(&tx));

        ric_rings_event_cursor_init(&tx, &cursor);
        assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
        assert(action.sample_offset == 20u &&
               action.group.kind == RIC_RINGS_NOTE_ON &&
               action.group.owner_id == first_owner);
        assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
        assert(action.sample_offset == 40u &&
               action.group.kind == RIC_RINGS_NOTE_OFF &&
               action.group.owner_id == first_owner);
        assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
        assert(action.sample_offset == 40u &&
               action.group.kind == RIC_RINGS_NOTE_ON &&
               action.group.owner_id == second_owner);
        assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
        assert(action.sample_offset == 45u &&
               action.group.kind == RIC_RINGS_NOTE_OFF &&
               action.group.owner_id == second_owner);
        assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));
    }
    /* Track-wide silence may discard the active owner without resetting
     * allocator history. A later ARP activation must receive a fresh ID. */
    {
        ric_rings_arp_event_producer_t producer;
        uint16_t first_owner;
        ric_rings_arp_event_producer_init(&producer);
        ric_rings_event_transaction_init(&tx, 64u);
        assert(ric_rings_arp_event_producer_on(&tx, &producer,
            3u, chord, 4u, 100u));
        first_owner = producer.owner_id;
        assert(first_owner == 1u && producer.allocator.last == first_owner);
        ric_rings_arp_event_producer_forget(&producer);
        assert(!producer.owner_id && !producer.note_count);
        assert(producer.allocator.last == first_owner);

        ric_rings_event_transaction_init(&tx, 64u);
        assert(ric_rings_arp_event_producer_on(&tx, &producer,
            4u, chord, 4u, 100u));
        assert(producer.owner_id == 2u && producer.owner_id != first_owner);
        assert(tx.arp.count == 1u && ric_rings_event_transaction_validate(&tx));
    }
    puts("Rings ARP owner transaction adapter: PASS");
    return 0;
}
