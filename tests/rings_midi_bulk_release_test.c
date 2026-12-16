#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "firmware/src/rings_event_transaction.h"

static ric_rings_note_group_t midi_group(uint16_t offset, uint8_t note)
{
    ric_rings_note_group_t g = {offset, (uint16_t)(note + 1u),
        RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 1u, 100u,
        {note, 0u, 0u, 0u}};
    return g;
}

int main(void)
{
    uint8_t mask[16];
    ric_rings_midi_bulk_release_t bulk, unchanged;
    ric_rings_event_transaction_t tx;
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action;
    ric_rings_note_group_t g;
    uint32_t i;

    ric_rings_midi_owner_mask_clear(mask);
    assert(ric_rings_midi_owner_mask_empty(mask));
    assert(ric_rings_midi_owner_mask_set(mask, 0u));
    assert(ric_rings_midi_owner_mask_set(mask, 63u));
    assert(ric_rings_midi_owner_mask_set(mask, 64u));
    assert(ric_rings_midi_owner_mask_set(mask, 127u));
    assert(!ric_rings_midi_owner_mask_set(mask, 128u));
    assert(ric_rings_midi_owner_mask_has(mask, 0u));
    assert(ric_rings_midi_owner_mask_has(mask, 63u));
    assert(ric_rings_midi_owner_mask_has(mask, 64u));
    assert(ric_rings_midi_owner_mask_has(mask, 127u));
    assert(!ric_rings_midi_owner_mask_has(mask, 62u));
    assert(ric_rings_midi_bulk_release_build(&bulk, 32u, 7u, 15u, mask));
    assert(bulk.channel == 15u && bulk.sample_offset == 7u);
    assert(ric_rings_midi_bulk_release_valid(&bulk, 32u));

    unchanged = bulk;
    assert(!ric_rings_midi_bulk_release_build(&bulk, 32u, 7u, 16u, mask));
    assert(memcmp(&bulk, &unchanged, sizeof(bulk)) == 0);
    ric_rings_midi_owner_mask_clear(mask);
    assert(!ric_rings_midi_bulk_release_build(&bulk, 32u, 7u, 0u, mask));
    assert(memcmp(&bulk, &unchanged, sizeof(bulk)) == 0);
    assert(sizeof(ric_rings_midi_bulk_release_t) == 20u);
    assert(sizeof(ric_rings_event_transaction_t) <= 4400u);

    /* Same-sample FIFO order survives mixing ordinary groups and bulk masks. */
    ric_rings_midi_owner_mask_set(mask, 60u);
    assert(ric_rings_midi_bulk_release_build(&bulk, 32u, 4u, 2u, mask));
    ric_rings_event_transaction_init(&tx, 32u);
    g = midi_group(4u, 60u);
    assert(ric_rings_event_push_midi(&tx, &g));
    assert(ric_rings_event_push_midi_bulk_release(&tx, &bulk));
    g = midi_group(4u, 61u);
    assert(ric_rings_event_push_midi(&tx, &g));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_NOTE_GROUP && action.group.notes[0] == 60u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_MIDI_RELEASE_MASK);
    assert(action.midi_bulk.channel == 2u &&
           ric_rings_midi_owner_mask_has(action.midi_bulk.owners, 60u));
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_NOTE_GROUP && action.group.notes[0] == 61u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* Sample-time ordering is independent of FIFO insertion ordering. */
    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_midi_bulk_release_build(&bulk, 32u, 8u, 1u, mask));
    assert(ric_rings_event_push_midi_bulk_release(&tx, &bulk));
    g = midi_group(3u, 62u);
    assert(ric_rings_event_push_midi(&tx, &g));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.sample_offset == 3u && action.kind == RIC_RINGS_ACTION_NOTE_GROUP);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.sample_offset == 8u && action.kind == RIC_RINGS_ACTION_MIDI_RELEASE_MASK);

    /* 64 queued packets can each expand to a release+on (128 groups).
     * Up to 16 route-owner changes add one channel mask apiece. */
    ric_rings_event_transaction_init(&tx, 32u);
    for (i = 0u; i < 128u; ++i) {
        g = midi_group(0u, (uint8_t)(i & 127u));
        assert(ric_rings_event_push_midi(&tx, &g));
    }
    for (i = 0u; i < 16u; ++i) {
        assert(ric_rings_midi_bulk_release_build(&bulk, 32u, 0u, i, mask));
        assert(ric_rings_event_push_midi_bulk_release(&tx, &bulk));
    }
    assert(tx.midi_event_count == 144u);
    assert(ric_rings_event_transaction_validate(&tx));

    /* The 145th combined MIDI action poisons both representations atomically. */
    g = midi_group(0u, 100u);
    assert(!ric_rings_event_push_midi(&tx, &g));
    assert(tx.midi.overflow && tx.midi_bulk_overflow);
    assert(tx.midi.count == 0u && tx.midi_bulk_count == 0u);
    assert(!ric_rings_event_transaction_validate(&tx));

    puts("Rings MIDI bulk owner release: PASS");
    return 0;
}
