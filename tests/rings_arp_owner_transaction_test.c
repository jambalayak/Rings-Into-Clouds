#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_arp_owner_transaction.h"

int main(void)
{
    ric_rings_event_transaction_t tx;
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action;
    const uint8_t chord[] = {48u,55u,60u,64u};
    const uint8_t invalid[] = {48u,48u};
    uint32_t count = 0u;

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
    assert(!ric_rings_event_transaction_validate(&tx));
    puts("Rings ARP owner transaction adapter: PASS");
    return 0;
}
