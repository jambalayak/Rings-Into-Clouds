#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_arp_owner_state.h"
int main(void)
{
    ric_rings_event_transaction_t tx;
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action;
    ric_rings_arp_owner_state_t state;
    ric_rings_owner_allocator_t allocator;
    const uint8_t a[]={48u,55u,60u,64u}, b[]={50u,57u,62u};
    uint16_t first;
    ric_rings_arp_owner_state_init(&state);
    ric_rings_owner_allocator_init(&allocator);
    ric_rings_event_transaction_init(&tx,64u);
    assert(ric_rings_arp_owner_fire(&state,&allocator,&tx,5u,a,4u,100u));
    first=state.owner_id;
    assert(first && state.count==4u && state.notes[3]==64u);
    assert(ric_rings_arp_owner_retrigger(&state,&tx,12u));
    assert(ric_rings_arp_owner_fire(&state,&allocator,&tx,24u,b,3u,90u));
    assert(state.owner_id!=first && state.count==3u && state.notes[0]==50u);
    assert(ric_rings_arp_owner_release(&state,&tx,40u));
    assert(!state.owner_id && !state.count);
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx,&cursor);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.sample_offset==5u && action.group.kind==RIC_RINGS_NOTE_ON);
    assert(action.group.owner_id==first && action.group.note_count==4u);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.sample_offset==12u && action.group.kind==RIC_RINGS_NOTE_RETRIGGER);
    assert(action.group.owner_id==first);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.sample_offset==24u && action.group.kind==RIC_RINGS_NOTE_OFF);
    assert(action.group.owner_id==first && action.group.note_count==4u);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.sample_offset==24u && action.group.kind==RIC_RINGS_NOTE_ON);
    assert(action.group.owner_id!=first && action.group.note_count==3u);
    assert(ric_rings_event_transaction_next(&tx,&cursor,&action));
    assert(action.sample_offset==40u && action.group.kind==RIC_RINGS_NOTE_OFF);
    assert(action.group.note_count==3u);
    assert(!ric_rings_event_transaction_next(&tx,&cursor,&action));
    ric_rings_event_transaction_init(&tx,64u);
    ric_rings_arp_owner_state_init(&state);
    assert(!ric_rings_arp_owner_fire(&state,&allocator,&tx,0u,a,4u,0u));
    assert(!state.owner_id && !state.count && !tx.arp.count);
    assert(ric_rings_arp_owner_fire(&state,&allocator,&tx,1u,a,4u,80u));
    assert(!ric_rings_arp_owner_fire(&state,&allocator,&tx,64u,b,3u,80u));
    assert(state.count==4u && state.notes[0]==48u);
    assert(!tx.arp.overflow && tx.arp.count==1u); /* invalid offset rejected before lane mutation */
    puts("Rings ARP stable chord owner state: PASS");
    return 0;
}