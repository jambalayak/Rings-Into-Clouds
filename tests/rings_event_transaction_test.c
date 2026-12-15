#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "firmware/src/rings_event_transaction.h"

static ric_rings_note_group_t group(uint16_t offset, uint8_t kind,
                                    uint8_t source, uint8_t note)
{
    ric_rings_note_group_t g = {offset, kind, source, 1u,
                                (uint8_t)(kind == RIC_RINGS_NOTE_ON ? 100u : 0u),
                                {note, 0u, 0u, 0u}};
    return g;
}

int main(void)
{
    ric_rings_event_transaction_t tx;
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action;
    ric_rings_note_group_t g;
    uint32_t i, total = 0u;

    assert(sizeof(ric_rings_note_group_t) == 10u);
    assert(sizeof(ric_rings_event_transaction_t) <= 2200u);

    ric_rings_event_transaction_init(&tx, 32u);
    ric_rings_event_request_release_all(&tx);
    g = group(4u, RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 60u);
    assert(ric_rings_event_push_keyboard(&tx, &g));
    g = group(4u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 60u);
    assert(ric_rings_event_push_midi(&tx, &g));
    g = group(8u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 64u);
    assert(ric_rings_event_push_sequencer(&tx, &g));
    g = group(8u, RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, 64u);
    assert(ric_rings_event_push_arp(&tx, &g));
    assert(ric_rings_event_push_strum(&tx, 8u, RIC_RINGS_STRUM_T1));
    assert(ric_rings_event_transaction_validate(&tx));

    ric_rings_event_cursor_init(&tx, &cursor);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_RELEASE_ALL && action.sample_offset == 0u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.lane == RIC_RINGS_LANE_KEYBOARD && action.sample_offset == 4u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.lane == RIC_RINGS_LANE_MIDI && action.sample_offset == 4u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.lane == RIC_RINGS_LANE_SEQUENCER && action.sample_offset == 8u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.lane == RIC_RINGS_LANE_ARP && action.sample_offset == 8u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_STRUM && action.sample_offset == 8u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* Fill every source lane to its independently audited maximum. */
    ric_rings_event_transaction_init(&tx, 32u);
    for (i = 0u; i < RIC_RINGS_NOTE_GROUP_CAPACITY; ++i) {
        g = group((uint16_t)(i % 32u), RIC_RINGS_NOTE_ON,
                  RIC_RINGS_NOTE_SOURCE_MIDI, (uint8_t)(i % 128u));
        assert(ric_rings_event_push_midi(&tx, &g));
    }
    for (i = 0u; i < RIC_RINGS_KEYBOARD_GROUP_CAPACITY; ++i) {
        g = group((uint16_t)(i % 32u), RIC_RINGS_NOTE_ON,
                  RIC_RINGS_NOTE_SOURCE_KEYBOARD, (uint8_t)(i % 128u));
        assert(ric_rings_event_push_keyboard(&tx, &g));
    }
    for (i = 0u; i < RIC_RINGS_SEQ_GROUP_CAPACITY; ++i) {
        g = group((uint16_t)(i % 32u), RIC_RINGS_NOTE_ON,
                  RIC_RINGS_NOTE_SOURCE_SEQUENCER, (uint8_t)(i % 128u));
        assert(ric_rings_event_push_sequencer(&tx, &g));
    }
    for (i = 0u; i < RIC_RINGS_ARP_GROUP_CAPACITY; ++i) {
        g = group((uint16_t)(i % 32u), RIC_RINGS_NOTE_ON,
                  RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, (uint8_t)(i % 128u));
        assert(ric_rings_event_push_arp(&tx, &g));
    }
    assert(ric_rings_event_push_strum(&tx, 0u, RIC_RINGS_STRUM_T1));
    assert(ric_rings_event_push_strum(&tx, 31u, RIC_RINGS_STRUM_T2));
    assert(ric_rings_event_transaction_validate(&tx));
    total = tx.midi.count + tx.keyboard.count + tx.sequencer.count + tx.arp.count;
    assert(total == 214u);
    ric_rings_event_cursor_init(&tx, &cursor);
    while (ric_rings_event_transaction_next(&tx, &cursor, &action))
        ;
    assert(cursor.midi == 128u && cursor.keyboard == 27u &&
           cursor.sequencer == 45u && cursor.arp == 14u && cursor.strum == 2u);

    /* Overflow or malformed input poisons the complete transaction. */
    ric_rings_event_transaction_init(&tx, 32u);
    for (i = 0u; i < RIC_RINGS_SEQ_GROUP_CAPACITY; ++i) {
        g = group(0u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 60u);
        assert(ric_rings_event_push_sequencer(&tx, &g));
    }
    assert(!ric_rings_event_push_sequencer(&tx, &g));
    assert(tx.sequencer.overflow && tx.sequencer.count == 0u);
    assert(!ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    ric_rings_event_transaction_init(&tx, 32u);
    g = group(0u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 60u);
    g.note_count = 5u;
    assert(!ric_rings_event_push_keyboard(&tx, &g));
    assert(tx.keyboard.overflow && !ric_rings_event_transaction_validate(&tx));

    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_event_push_strum(&tx, 0u, RIC_RINGS_STRUM_T1));
    assert(ric_rings_event_push_strum(&tx, 0u, RIC_RINGS_STRUM_T2));
    assert(!ric_rings_event_push_strum(&tx, 0u, RIC_RINGS_STRUM_T1));
    assert(tx.strum.overflow && !ric_rings_event_transaction_validate(&tx));

    /* Validation must defend against callers mutating public lane storage. */
    ric_rings_event_transaction_init(&tx, 32u);
    g = group(4u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 60u);
    assert(ric_rings_event_push_keyboard(&tx, &g));
    g = group(8u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 61u);
    assert(ric_rings_event_push_keyboard(&tx, &g));
    tx.keyboard.groups[1].sample_offset = 2u;
    assert(!ric_rings_event_transaction_validate(&tx));

    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_event_push_strum(&tx, 4u, RIC_RINGS_STRUM_T1));
    tx.strum.events[0].reserved = 1u;
    assert(!ric_rings_event_transaction_validate(&tx));

    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_event_push_strum(&tx, 8u, RIC_RINGS_STRUM_T1));
    assert(ric_rings_event_push_strum(&tx, 4u, RIC_RINGS_STRUM_T2));
    /* Push sorts normally; corrupt storage to emulate an invalid producer. */
    tx.strum.events[0].sample_offset = 12u;
    assert(!ric_rings_event_transaction_validate(&tx));

    printf("transaction: bytes=%u note_groups=%u strums=%u\n",
           (unsigned)sizeof(ric_rings_event_transaction_t), total,
           RIC_RINGS_STRUM_CAPACITY);
    return 0;
}
